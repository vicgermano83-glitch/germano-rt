#include <jni.h>
#include "dev_vicgermano_germanort_nativebridge_NativeRendererBridge.h"
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <new>
#include <limits>
#include <mutex>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <windows.h>
#  define SDL3_CALL __cdecl
#else
#  include <dlfcn.h>
#  define SDL3_CALL
#endif

struct SDL_Window; // Opaque SDL3 window; SDL owns its allocation.

namespace {
constexpr std::uint64_t SDL_WINDOW_HIDDEN_FLAG = 0x0000000000000008ULL;
constexpr std::uint64_t SDL_WINDOW_VULKAN_FLAG = 0x0000000010000000ULL;

using CreateWindow = SDL_Window * (SDL3_CALL *)(const char *, int, int, std::uint64_t);
using DestroyWindow = void (SDL3_CALL *)(SDL_Window *);
using GetWindowFlags = std::uint64_t (SDL3_CALL *)(SDL_Window *);
using GetWindowSizeInPixels = bool (SDL3_CALL *)(SDL_Window *, int *, int *);
using GetError = const char *(SDL3_CALL *)();
using GetInstanceExtensions = const char * const *(SDL3_CALL *)(std::uint32_t *);
using SdlFunctionPointer = void (SDL3_CALL *)(void);
using GetVkGetInstanceProcAddr = SdlFunctionPointer (SDL3_CALL *)();
using CreateSurface = bool (SDL3_CALL *)(SDL_Window *, VkInstance, const VkAllocationCallbacks *, VkSurfaceKHR *);
using DestroySurface = void (SDL3_CALL *)(VkInstance, VkSurfaceKHR, const VkAllocationCallbacks *);

class SdlApi {
public:
    bool ensureLoaded(std::string &error) {
        std::lock_guard<std::mutex> guard(mutex_);
        if (loaded_) return true;
        if (!attempted_) {
            attempted_ = true;
            error_ = loadSymbols();
        }
        if (!error_.empty()) {
            error = error_;
            return false;
        }
        loaded_ = true;
        return true;
    }

    CreateWindow createWindow = nullptr; // Optional helper-window support.
    DestroyWindow destroyWindow = nullptr;
    GetWindowFlags getWindowFlags = nullptr;
    GetWindowSizeInPixels getWindowSizeInPixels = nullptr;
    GetError getError = nullptr;
    GetInstanceExtensions getInstanceExtensions = nullptr;
    GetVkGetInstanceProcAddr getVkGetInstanceProcAddr = nullptr;
    CreateSurface createSurface = nullptr;
    DestroySurface destroySurface = nullptr;

    std::string lastError() const {
        if (!getError) return "SDL_GetError is unavailable";
        const char *message = getError();
        return message ? std::string(message) : std::string("unknown SDL3 error");
    }

private:
    std::string loadSymbols() {
#if defined(_WIN32)
        module_ = GetModuleHandleW(L"SDL3.dll");
        if (!module_) module_ = GetModuleHandleW(L"SDL3");
        if (!module_) {
            return "SDL3.dll is not loaded. Minecraft must initialize SDL3 before the native bridge.";
        }
#else
#  if defined(__APPLE__)
        const char *names[] = {"libSDL3.dylib", "SDL3"};
#  else
        const char *names[] = {"libSDL3.so.0", "libSDL3.so", "SDL3"};
#  endif
        for (const char *name : names) {
            module_ = dlopen(name, RTLD_NOW | RTLD_NOLOAD);
            if (module_) break;
        }
        if (!module_) return "Could not locate the SDL3 runtime already loaded by LWJGL.";
#endif

        createWindow = resolveOptional<CreateWindow>("SDL_CreateWindow");
        destroyWindow = resolveOptional<DestroyWindow>("SDL_DestroyWindow");
        getWindowFlags = resolve<GetWindowFlags>("SDL_GetWindowFlags");
        getWindowSizeInPixels = resolve<GetWindowSizeInPixels>("SDL_GetWindowSizeInPixels");
        getError = resolve<GetError>("SDL_GetError");
        getInstanceExtensions = resolve<GetInstanceExtensions>("SDL_Vulkan_GetInstanceExtensions");
        getVkGetInstanceProcAddr = resolve<GetVkGetInstanceProcAddr>("SDL_Vulkan_GetVkGetInstanceProcAddr");
        createSurface = resolve<CreateSurface>("SDL_Vulkan_CreateSurface");
        destroySurface = resolve<DestroySurface>("SDL_Vulkan_DestroySurface");

        if (!getWindowFlags || !getWindowSizeInPixels || !getInstanceExtensions ||
            !getVkGetInstanceProcAddr || !createSurface || !destroySurface) {
            return missing_.empty() ? "SDL3 Vulkan exports are unavailable."
                                    : "Missing SDL3 exports: " + missing_;
        }
        return {};
    }

    template <typename T>
    T resolve(const char *name) {
#if defined(_WIN32)
        auto address = GetProcAddress(module_, name);
#else
        auto address = dlsym(module_, name);
#endif
        if (!address) {
            if (!missing_.empty()) missing_ += ", ";
            missing_ += name;
            return nullptr;
        }
        return reinterpret_cast<T>(address);
    }


    template <typename T>
    T resolveOptional(const char *name) {
#if defined(_WIN32)
        auto address = GetProcAddress(module_, name);
#else
        auto address = dlsym(module_, name);
#endif
        return address ? reinterpret_cast<T>(address) : nullptr;
    }

    std::mutex mutex_;
    bool attempted_ = false;
    bool loaded_ = false;
    std::string error_;
    std::string missing_;
#if defined(_WIN32)
    HMODULE module_ = nullptr; // borrowed from Minecraft's process
#else
    void *module_ = nullptr;   // acquired with RTLD_NOLOAD; kept for process lifetime
#endif
};

SdlApi &api() {
    static SdlApi instance;
    return instance;
}

template <typename T>
T fromJavaLong(jlong value) {
    if constexpr (std::is_pointer_v<T>) {
        return reinterpret_cast<T>(static_cast<std::uintptr_t>(value));
    } else {
        return static_cast<T>(value);
    }
}

template <typename T>
jlong toJavaLong(T value) {
    if constexpr (std::is_pointer_v<T>) {
        return static_cast<jlong>(reinterpret_cast<std::uintptr_t>(value));
    } else {
        return static_cast<jlong>(value);
    }
}

void throwJava(JNIEnv *env, const char *name, const std::string &message) {
    jclass type = env->FindClass(name);
    if (!type) return;
    env->ThrowNew(type, message.c_str());
    env->DeleteLocalRef(type);
}

bool ensureApi(JNIEnv *env) {
    std::string error;
    if (api().ensureLoaded(error)) return true;
    throwJava(env, "java/lang/IllegalStateException", error);
    return false;
}

bool getWindow(JNIEnv *env, jlong raw, SDL_Window **window) {
    if (raw == 0) {
        throwJava(env, "java/lang/IllegalArgumentException", "SDL window handle is zero.");
        return false;
    }
    *window = fromJavaLong<SDL_Window *>(raw);
    return true;
}

bool requireVulkanWindow(JNIEnv *env, SDL_Window *window) {
    if ((api().getWindowFlags(window) & SDL_WINDOW_VULKAN_FLAG) != 0) return true;
    throwJava(
        env,
        "java/lang/IllegalStateException",
        "Minecraft's SDL3 window was not created with SDL_WINDOW_VULKAN. Select Prefer Vulkan in Graphics API settings and restart Minecraft."
    );
    return false;
}

PFN_vkGetInstanceProcAddr getVulkanProcAddr(JNIEnv *env) {
    const auto sdlProcAddr = api().getVkGetInstanceProcAddr();
    if (!sdlProcAddr) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_Vulkan_GetVkGetInstanceProcAddr failed: " + api().lastError());
        return nullptr;
    }
    return reinterpret_cast<PFN_vkGetInstanceProcAddr>(sdlProcAddr);
}

void destroyVulkanHandles(
    PFN_vkGetInstanceProcAddr getProcAddr,
    VkInstance instance,
    VkSurfaceKHR surface
) {
    if (instance == VK_NULL_HANDLE) return;

    if (surface != VK_NULL_HANDLE && api().destroySurface) {
        api().destroySurface(instance, surface, nullptr);
    }

    if (getProcAddr) {
        auto destroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(
            getProcAddr(instance, "vkDestroyInstance")
        );
        if (destroyInstance) destroyInstance(instance, nullptr);
    }
}
} // namespace

extern "C" {

JNIEXPORT jstring JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDescribeWindow(
    JNIEnv *env, jclass, jlong raw) {
    if (!ensureApi(env)) return nullptr;
    SDL_Window *window = nullptr;
    if (!getWindow(env, raw, &window)) return nullptr;

    const auto flags = api().getWindowFlags(window);
    int width = 0, height = 0;
    if (!api().getWindowSizeInPixels(window, &width, &height)) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_GetWindowSizeInPixels failed: " + api().lastError());
        return nullptr;
    }

    std::ostringstream out;
    out << "SDL3 window=0x" << std::hex << static_cast<std::uintptr_t>(raw)
        << " flags=0x" << flags << std::dec
        << " pixels=" << width << "x" << height
        << " Vulkan-capable=" << ((flags & SDL_WINDOW_VULKAN_FLAG) ? "yes" : "no");
    return env->NewStringUTF(out.str().c_str());
}

JNIEXPORT jintArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeGetWindowSizeInPixels(
    JNIEnv *env, jclass, jlong raw) {
    if (!ensureApi(env)) return nullptr;
    SDL_Window *window = nullptr;
    if (!getWindow(env, raw, &window)) return nullptr;

    int width = 0, height = 0;
    if (!api().getWindowSizeInPixels(window, &width, &height)) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_GetWindowSizeInPixels failed: " + api().lastError());
        return nullptr;
    }

    jint dimensions[] = {width, height};
    jintArray result = env->NewIntArray(2);
    if (result) env->SetIntArrayRegion(result, 0, 2, dimensions);
    return result;
}

JNIEXPORT jobjectArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeGetVulkanInstanceExtensions(
    JNIEnv *env, jclass, jlong raw) {
    if (!ensureApi(env)) return nullptr;
    SDL_Window *window = nullptr;
    if (!getWindow(env, raw, &window) || !requireVulkanWindow(env, window)) return nullptr;

    std::uint32_t count = 0;
    const char * const *names = api().getInstanceExtensions(&count);
    if (!names) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_Vulkan_GetInstanceExtensions failed: " + api().lastError());
        return nullptr;
    }
    if (count > 128) {
        throwJava(env, "java/lang/IllegalStateException", "SDL3 returned too many Vulkan extensions.");
        return nullptr;
    }

    jclass stringType = env->FindClass("java/lang/String");
    if (!stringType) return nullptr;
    jobjectArray result = env->NewObjectArray(static_cast<jsize>(count), stringType, nullptr);
    env->DeleteLocalRef(stringType);
    if (!result) return nullptr;

    for (std::uint32_t i = 0; i < count; ++i) {
        if (!names[i]) {
            throwJava(env, "java/lang/IllegalStateException", "SDL3 returned a null extension name.");
            return nullptr;
        }
        jstring value = env->NewStringUTF(names[i]);
        if (!value) return nullptr;
        env->SetObjectArrayElement(result, static_cast<jsize>(i), value);
        env->DeleteLocalRef(value);
        if (env->ExceptionCheck()) return nullptr;
    }
    return result;
}

JNIEXPORT jlong JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateVulkanSurface(
    JNIEnv *env, jclass, jlong rawWindow, jlong rawInstance) {
    if (!ensureApi(env)) return 0;
    SDL_Window *window = nullptr;
    if (!getWindow(env, rawWindow, &window) || !requireVulkanWindow(env, window)) return 0;
    if (rawInstance == 0) {
        throwJava(env, "java/lang/IllegalArgumentException", "VkInstance handle is zero.");
        return 0;
    }

    VkSurfaceKHR surface = VK_NULL_HANDLE;
    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    if (!api().createSurface(window, instance, nullptr, &surface)) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_Vulkan_CreateSurface failed: " + api().lastError());
        return 0;
    }
    return toJavaLong(surface);
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyVulkanSurface(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawSurface) {
    if (!ensureApi(env) || rawInstance == 0 || rawSurface == 0) return;
    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkSurfaceKHR surface = fromJavaLong<VkSurfaceKHR>(rawSurface);
    api().destroySurface(instance, surface, nullptr);
}



JNIEXPORT jlong JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateHiddenVulkanWindow(
    JNIEnv *env, jclass) {
    if (!ensureApi(env)) return 0;
    if (!api().createWindow || !api().destroyWindow) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL3 does not expose SDL_CreateWindow/SDL_DestroyWindow for the isolated Vulkan probe.");
        return 0;
    }

    const std::uint64_t flags = SDL_WINDOW_HIDDEN_FLAG | SDL_WINDOW_VULKAN_FLAG;
    SDL_Window *window = api().createWindow(
        "Germano RTX Beta 1 isolated Vulkan probe", 16, 16, flags);
    if (!window) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_CreateWindow for the hidden Vulkan probe failed: " + api().lastError());
        return 0;
    }
    return toJavaLong(window);
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyHiddenVulkanWindow(
    JNIEnv *env, jclass, jlong rawWindow) {
    if (!ensureApi(env) || rawWindow == 0) return;
    if (!api().destroyWindow) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_DestroyWindow is unavailable while closing the isolated Vulkan probe.");
        return;
    }
    api().destroyWindow(fromJavaLong<SDL_Window *>(rawWindow));
}

JNIEXPORT jlongArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateVulkanProbe(
    JNIEnv *env, jclass, jlong rawWindow) {
    if (!ensureApi(env)) return nullptr;
    SDL_Window *window = nullptr;
    if (!getWindow(env, rawWindow, &window) || !requireVulkanWindow(env, window)) return nullptr;

    std::uint32_t extensionCount = 0;
    const char * const *extensionNames = api().getInstanceExtensions(&extensionCount);
    if (!extensionNames) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL_Vulkan_GetInstanceExtensions failed: " + api().lastError());
        return nullptr;
    }
    if (extensionCount == 0 || extensionCount > 128) {
        throwJava(env, "java/lang/IllegalStateException",
                  "SDL3 returned an invalid Vulkan instance extension count.");
        return nullptr;
    }

    std::vector<const char *> extensions;
    extensions.reserve(extensionCount);
    for (std::uint32_t i = 0; i < extensionCount; ++i) {
        if (!extensionNames[i]) {
            throwJava(env, "java/lang/IllegalStateException",
                      "SDL3 returned a null Vulkan instance extension name.");
            return nullptr;
        }
        extensions.push_back(extensionNames[i]);
    }

    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return nullptr;

    auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(
        getProcAddr(VK_NULL_HANDLE, "vkCreateInstance")
    );
    if (!createInstance) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Vulkan loader did not expose vkCreateInstance.");
        return nullptr;
    }

    VkApplicationInfo applicationInfo{};
    applicationInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    applicationInfo.pApplicationName = "Germano RTX";
    applicationInfo.applicationVersion = VK_MAKE_VERSION(0, 2, 0);
    applicationInfo.pEngineName = "Germano RTX native probe";
    applicationInfo.engineVersion = VK_MAKE_VERSION(0, 2, 0);
    applicationInfo.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &applicationInfo;
    createInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    VkInstance instance = VK_NULL_HANDLE;
    const VkResult createResult = createInstance(&createInfo, nullptr, &instance);
    if (createResult != VK_SUCCESS || instance == VK_NULL_HANDLE) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkCreateInstance failed with VkResult " + std::to_string(createResult) + ".");
        return nullptr;
    }

    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!api().createSurface(window, instance, nullptr, &surface)) {
        const std::string message = "SDL_Vulkan_CreateSurface failed: " + api().lastError();
        destroyVulkanHandles(getProcAddr, instance, VK_NULL_HANDLE);
        throwJava(env, "java/lang/IllegalStateException", message);
        return nullptr;
    }

    jlong values[] = {toJavaLong(instance), toJavaLong(surface)};
    jlongArray result = env->NewLongArray(2);
    if (!result) {
        destroyVulkanHandles(getProcAddr, instance, surface);
        return nullptr;
    }
    env->SetLongArrayRegion(result, 0, 2, values);
    if (env->ExceptionCheck()) {
        destroyVulkanHandles(getProcAddr, instance, surface);
        return nullptr;
    }
    return result;
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyVulkanProbe(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawSurface) {
    if (!ensureApi(env)) return;
    if (rawInstance == 0) {
        if (rawSurface != 0) {
            throwJava(env, "java/lang/IllegalArgumentException",
                      "Cannot destroy a VkSurfaceKHR without its VkInstance.");
        }
        return;
    }

    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return;
    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkSurfaceKHR surface = fromJavaLong<VkSurfaceKHR>(rawSurface);
    destroyVulkanHandles(getProcAddr, instance, surface);
}


JNIEXPORT jlongArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateVulkanDeviceProbe(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawSurface) {
    if (!ensureApi(env)) return nullptr;
    if (rawInstance == 0 || rawSurface == 0) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "VkInstance and VkSurfaceKHR handles are required to select a Vulkan device.");
        return nullptr;
    }

    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkSurfaceKHR surface = fromJavaLong<VkSurfaceKHR>(rawSurface);
    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return nullptr;

    const auto enumeratePhysicalDevices = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        getProcAddr(instance, "vkEnumeratePhysicalDevices"));
    const auto getPhysicalDeviceProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        getProcAddr(instance, "vkGetPhysicalDeviceProperties"));
    const auto getQueueFamilyProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
        getProcAddr(instance, "vkGetPhysicalDeviceQueueFamilyProperties"));
    const auto getSurfaceSupport = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(
        getProcAddr(instance, "vkGetPhysicalDeviceSurfaceSupportKHR"));
    const auto enumerateDeviceExtensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
        getProcAddr(instance, "vkEnumerateDeviceExtensionProperties"));
    const auto createDevice = reinterpret_cast<PFN_vkCreateDevice>(
        getProcAddr(instance, "vkCreateDevice"));
    const auto getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(instance, "vkGetDeviceProcAddr"));

    if (!enumeratePhysicalDevices || !getPhysicalDeviceProperties ||
        !getQueueFamilyProperties || !getSurfaceSupport ||
        !enumerateDeviceExtensions || !createDevice || !getDeviceProcAddr) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The Vulkan loader did not expose the functions required for physical-device selection.");
        return nullptr;
    }

    std::uint32_t physicalDeviceCount = 0;
    VkResult result = enumeratePhysicalDevices(instance, &physicalDeviceCount, nullptr);
    if (result != VK_SUCCESS || physicalDeviceCount == 0) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkEnumeratePhysicalDevices failed or returned no devices (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }

    std::vector<VkPhysicalDevice> physicalDevices(physicalDeviceCount);
    result = enumeratePhysicalDevices(instance, &physicalDeviceCount, physicalDevices.data());
    if (result != VK_SUCCESS) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Could not read the Vulkan physical-device list (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }
    physicalDevices.resize(physicalDeviceCount);

    struct Candidate {
        VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
        VkPhysicalDeviceProperties properties{};
        std::uint32_t graphicsFamily = 0;
        std::uint32_t presentFamily = 0;
        std::uint64_t score = 0;
    };

    constexpr std::uint32_t invalidFamily = std::numeric_limits<std::uint32_t>::max();
    std::vector<Candidate> candidates;
    candidates.reserve(physicalDevices.size());

    for (VkPhysicalDevice physicalDevice : physicalDevices) {
        Candidate candidate{};
        candidate.physicalDevice = physicalDevice;
        getPhysicalDeviceProperties(physicalDevice, &candidate.properties);

        std::uint32_t extensionCount = 0;
        VkResult extensionResult = enumerateDeviceExtensions(
            physicalDevice, nullptr, &extensionCount, nullptr);
        if (extensionResult != VK_SUCCESS || extensionCount == 0) continue;

        std::vector<VkExtensionProperties> deviceExtensions(extensionCount);
        extensionResult = enumerateDeviceExtensions(
            physicalDevice, nullptr, &extensionCount, deviceExtensions.data());
        if (extensionResult != VK_SUCCESS) continue;

        bool hasSwapchainExtension = false;
        for (const auto &extension : deviceExtensions) {
            if (std::string(extension.extensionName) == VK_KHR_SWAPCHAIN_EXTENSION_NAME) {
                hasSwapchainExtension = true;
                break;
            }
        }
        if (!hasSwapchainExtension) continue;

        std::uint32_t familyCount = 0;
        getQueueFamilyProperties(physicalDevice, &familyCount, nullptr);
        if (familyCount == 0) continue;

        std::vector<VkQueueFamilyProperties> families(familyCount);
        getQueueFamilyProperties(physicalDevice, &familyCount, families.data());
        families.resize(familyCount);

        std::uint32_t firstGraphicsFamily = invalidFamily;
        std::uint32_t firstPresentFamily = invalidFamily;
        std::uint32_t graphicsFamily = invalidFamily;
        std::uint32_t presentFamily = invalidFamily;

        for (std::uint32_t familyIndex = 0; familyIndex < familyCount; ++familyIndex) {
            const auto &family = families[familyIndex];
            if (family.queueCount == 0) continue;

            const bool supportsGraphics =
                (family.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
            VkBool32 supportsPresent = VK_FALSE;
            const VkResult surfaceResult = getSurfaceSupport(
                physicalDevice, familyIndex, surface, &supportsPresent);
            if (surfaceResult != VK_SUCCESS) continue;

            if (supportsGraphics && firstGraphicsFamily == invalidFamily) {
                firstGraphicsFamily = familyIndex;
            }
            if (supportsPresent == VK_TRUE && firstPresentFamily == invalidFamily) {
                firstPresentFamily = familyIndex;
            }

            if (supportsGraphics && supportsPresent == VK_TRUE) {
                graphicsFamily = familyIndex;
                presentFamily = familyIndex;
                break;
            }
        }

        if (graphicsFamily == invalidFamily) graphicsFamily = firstGraphicsFamily;
        if (presentFamily == invalidFamily) presentFamily = firstPresentFamily;
        if (graphicsFamily == invalidFamily || presentFamily == invalidFamily) continue;

        candidate.graphicsFamily = graphicsFamily;
        candidate.presentFamily = presentFamily;

        switch (candidate.properties.deviceType) {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                candidate.score = 10000;
                break;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                candidate.score = 5000;
                break;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
                candidate.score = 3000;
                break;
            case VK_PHYSICAL_DEVICE_TYPE_CPU:
                candidate.score = 1000;
                break;
            default:
                candidate.score = 0;
                break;
        }
        if (graphicsFamily == presentFamily) candidate.score += 500;
        if (candidate.properties.vendorID == 0x10DE) candidate.score += 100; // NVIDIA tie-breaker
        candidates.push_back(candidate);
    }

    if (candidates.empty()) {
        throwJava(env, "java/lang/IllegalStateException",
                  "No Vulkan GPU supports graphics, presentation to Minecraft's SDL3 surface, "
                  "and VK_KHR_swapchain.");
        return nullptr;
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate &left, const Candidate &right) {
                  return left.score > right.score;
              });

    VkPhysicalDevice selectedPhysicalDevice = VK_NULL_HANDLE;
    VkDevice selectedDevice = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue presentQueue = VK_NULL_HANDLE;
    std::uint32_t selectedGraphicsFamily = invalidFamily;
    std::uint32_t selectedPresentFamily = invalidFamily;
    VkResult lastCreateResult = VK_ERROR_INITIALIZATION_FAILED;

    const float queuePriority = 1.0F;
    const char *enabledDeviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    for (const Candidate &candidate : candidates) {
        VkDeviceQueueCreateInfo queueInfos[2]{};
        std::uint32_t queueInfoCount = 1;

        queueInfos[0].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueInfos[0].queueFamilyIndex = candidate.graphicsFamily;
        queueInfos[0].queueCount = 1;
        queueInfos[0].pQueuePriorities = &queuePriority;

        if (candidate.presentFamily != candidate.graphicsFamily) {
            queueInfos[1].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            queueInfos[1].queueFamilyIndex = candidate.presentFamily;
            queueInfos[1].queueCount = 1;
            queueInfos[1].pQueuePriorities = &queuePriority;
            queueInfoCount = 2;
        }

        VkPhysicalDeviceFeatures enabledFeatures{};
        VkDeviceCreateInfo deviceInfo{};
        deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceInfo.queueCreateInfoCount = queueInfoCount;
        deviceInfo.pQueueCreateInfos = queueInfos;
        deviceInfo.enabledExtensionCount = 1;
        deviceInfo.ppEnabledExtensionNames = enabledDeviceExtensions;
        deviceInfo.pEnabledFeatures = &enabledFeatures;

        VkDevice device = VK_NULL_HANDLE;
        const VkResult createResult = createDevice(
            candidate.physicalDevice, &deviceInfo, nullptr, &device);
        lastCreateResult = createResult;
        if (createResult != VK_SUCCESS || device == VK_NULL_HANDLE) continue;

        auto getQueue = reinterpret_cast<PFN_vkGetDeviceQueue>(
            getDeviceProcAddr(device, "vkGetDeviceQueue"));
        auto destroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(
            getDeviceProcAddr(device, "vkDestroyDevice"));
        if (!getQueue || !destroyDevice) {
            if (destroyDevice) destroyDevice(device, nullptr);
            throwJava(env, "java/lang/IllegalStateException",
                      "The Vulkan device was created, but required device entry points were unavailable.");
            return nullptr;
        }

        VkQueue candidateGraphicsQueue = VK_NULL_HANDLE;
        VkQueue candidatePresentQueue = VK_NULL_HANDLE;
        getQueue(device, candidate.graphicsFamily, 0, &candidateGraphicsQueue);
        getQueue(device, candidate.presentFamily, 0, &candidatePresentQueue);

        if (candidateGraphicsQueue == VK_NULL_HANDLE ||
            candidatePresentQueue == VK_NULL_HANDLE) {
            destroyDevice(device, nullptr);
            lastCreateResult = VK_ERROR_INITIALIZATION_FAILED;
            continue;
        }

        selectedPhysicalDevice = candidate.physicalDevice;
        selectedDevice = device;
        graphicsQueue = candidateGraphicsQueue;
        presentQueue = candidatePresentQueue;
        selectedGraphicsFamily = candidate.graphicsFamily;
        selectedPresentFamily = candidate.presentFamily;
        break;
    }

    if (selectedDevice == VK_NULL_HANDLE) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkCreateDevice failed for every compatible GPU (last VkResult " +
                  std::to_string(lastCreateResult) + ").");
        return nullptr;
    }

    jlong values[] = {
        toJavaLong(selectedPhysicalDevice),
        toJavaLong(selectedDevice),
        toJavaLong(graphicsQueue),
        toJavaLong(presentQueue),
        static_cast<jlong>(selectedGraphicsFamily),
        static_cast<jlong>(selectedPresentFamily)
    };
    jlongArray output = env->NewLongArray(6);
    if (!output) {
        auto destroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(
            getDeviceProcAddr(selectedDevice, "vkDestroyDevice"));
        if (destroyDevice) destroyDevice(selectedDevice, nullptr);
        return nullptr;
    }
    env->SetLongArrayRegion(output, 0, 6, values);
    if (env->ExceptionCheck()) {
        auto destroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(
            getDeviceProcAddr(selectedDevice, "vkDestroyDevice"));
        if (destroyDevice) destroyDevice(selectedDevice, nullptr);
        return nullptr;
    }
    return output;
}


JNIEXPORT jlongArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateVulkanSwapchainProbe(
    JNIEnv *env, jclass, jlong rawWindow, jlong rawInstance,
    jlong rawPhysicalDevice, jlong rawDevice, jlong rawSurface,
    jint rawGraphicsFamily, jint rawPresentFamily) {
    if (!ensureApi(env)) return nullptr;
    SDL_Window *window = nullptr;
    if (!getWindow(env, rawWindow, &window) || !requireVulkanWindow(env, window)) return nullptr;
    if (rawInstance == 0 || rawPhysicalDevice == 0 || rawDevice == 0 || rawSurface == 0 ||
        rawGraphicsFamily < 0 || rawPresentFamily < 0) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "A valid SDL window, Vulkan handles, and queue-family indices are required.");
        return nullptr;
    }

    int pixelWidth = 0;
    int pixelHeight = 0;
    if (!api().getWindowSizeInPixels(window, &pixelWidth, &pixelHeight) ||
        pixelWidth <= 0 || pixelHeight <= 0) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The SDL3 window has no usable pixel extent for a Vulkan swapchain: " +
                  api().lastError());
        return nullptr;
    }

    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkPhysicalDevice physicalDevice = fromJavaLong<VkPhysicalDevice>(rawPhysicalDevice);
    const VkDevice device = fromJavaLong<VkDevice>(rawDevice);
    const VkSurfaceKHR surface = fromJavaLong<VkSurfaceKHR>(rawSurface);
    const std::uint32_t graphicsFamily = static_cast<std::uint32_t>(rawGraphicsFamily);
    const std::uint32_t presentFamily = static_cast<std::uint32_t>(rawPresentFamily);

    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return nullptr;

    const auto getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(instance, "vkGetDeviceProcAddr"));
    const auto getSurfaceCapabilities = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(
        getProcAddr(instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR"));
    const auto getSurfaceFormats = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>(
        getProcAddr(instance, "vkGetPhysicalDeviceSurfaceFormatsKHR"));
    const auto getSurfacePresentModes = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>(
        getProcAddr(instance, "vkGetPhysicalDeviceSurfacePresentModesKHR"));
    if (!getDeviceProcAddr || !getSurfaceCapabilities || !getSurfaceFormats ||
        !getSurfacePresentModes) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The Vulkan loader did not expose the surface-query functions required for a swapchain.");
        return nullptr;
    }

    const auto createSwapchain = reinterpret_cast<PFN_vkCreateSwapchainKHR>(
        getDeviceProcAddr(device, "vkCreateSwapchainKHR"));
    const auto getSwapchainImages = reinterpret_cast<PFN_vkGetSwapchainImagesKHR>(
        getDeviceProcAddr(device, "vkGetSwapchainImagesKHR"));
    const auto destroySwapchain = reinterpret_cast<PFN_vkDestroySwapchainKHR>(
        getDeviceProcAddr(device, "vkDestroySwapchainKHR"));
    if (!createSwapchain || !getSwapchainImages || !destroySwapchain) {
        throwJava(env, "java/lang/IllegalStateException",
                  "VK_KHR_swapchain entry points are unavailable on the selected Vulkan device.");
        return nullptr;
    }

    VkSurfaceCapabilitiesKHR capabilities{};
    VkResult result = getSurfaceCapabilities(physicalDevice, surface, &capabilities);
    if (result != VK_SUCCESS) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed with VkResult " +
                  std::to_string(result) + ".");
        return nullptr;
    }
    if ((capabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The SDL3 Vulkan surface does not support color-attachment swapchain images.");
        return nullptr;
    }

    std::uint32_t formatCount = 0;
    result = getSurfaceFormats(physicalDevice, surface, &formatCount, nullptr);
    if (result != VK_SUCCESS || formatCount == 0 || formatCount > 256) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Could not enumerate Vulkan surface formats (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    result = getSurfaceFormats(physicalDevice, surface, &formatCount, formats.data());
    if (result != VK_SUCCESS) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Could not read Vulkan surface formats (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }
    formats.resize(formatCount);

    VkSurfaceFormatKHR selectedFormat = formats.front();
    if (formats.size() == 1 && formats.front().format == VK_FORMAT_UNDEFINED) {
        selectedFormat.format = VK_FORMAT_B8G8R8A8_SRGB;
        selectedFormat.colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    } else {
        constexpr VkFormat preferredFormats[] = {
            VK_FORMAT_B8G8R8A8_SRGB,
            VK_FORMAT_R8G8B8A8_SRGB,
            VK_FORMAT_B8G8R8A8_UNORM,
            VK_FORMAT_R8G8B8A8_UNORM
        };
        bool foundPreferred = false;
        for (VkFormat preferred : preferredFormats) {
            for (const auto &format : formats) {
                if (format.format == preferred &&
                    format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                    selectedFormat = format;
                    foundPreferred = true;
                    break;
                }
            }
            if (foundPreferred) break;
        }
    }

    std::uint32_t presentModeCount = 0;
    result = getSurfacePresentModes(physicalDevice, surface, &presentModeCount, nullptr);
    if (result != VK_SUCCESS || presentModeCount == 0 || presentModeCount > 256) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Could not enumerate Vulkan presentation modes (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    result = getSurfacePresentModes(physicalDevice, surface, &presentModeCount, presentModes.data());
    if (result != VK_SUCCESS) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Could not read Vulkan presentation modes (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }
    presentModes.resize(presentModeCount);
    if (std::find(presentModes.begin(), presentModes.end(), VK_PRESENT_MODE_FIFO_KHR) ==
        presentModes.end()) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The surface did not report the required VK_PRESENT_MODE_FIFO_KHR mode.");
        return nullptr;
    }

    VkExtent2D extent{};
    if (capabilities.currentExtent.width != std::numeric_limits<std::uint32_t>::max()) {
        extent = capabilities.currentExtent;
    } else {
        extent.width = std::clamp(static_cast<std::uint32_t>(pixelWidth),
            capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        extent.height = std::clamp(static_cast<std::uint32_t>(pixelHeight),
            capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The Vulkan surface reported a zero-sized swapchain extent.");
        return nullptr;
    }

    std::uint32_t imageCount = capabilities.minImageCount;
    if (imageCount < std::numeric_limits<std::uint32_t>::max()) ++imageCount;
    if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
        imageCount = capabilities.maxImageCount;
    }
    if (imageCount < capabilities.minImageCount) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The surface reported inconsistent image-count limits.");
        return nullptr;
    }

    constexpr VkCompositeAlphaFlagBitsKHR alphaOptions[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
    };
    VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    bool foundCompositeAlpha = false;
    for (VkCompositeAlphaFlagBitsKHR option : alphaOptions) {
        if ((capabilities.supportedCompositeAlpha & option) != 0) {
            compositeAlpha = option;
            foundCompositeAlpha = true;
            break;
        }
    }
    if (!foundCompositeAlpha) {
        throwJava(env, "java/lang/IllegalStateException",
                  "The Vulkan surface reported no supported composite-alpha mode.");
        return nullptr;
    }

    const std::uint32_t queueFamilies[] = {graphicsFamily, presentFamily};
    VkSwapchainCreateInfoKHR swapchainInfo{};
    swapchainInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchainInfo.surface = surface;
    swapchainInfo.minImageCount = imageCount;
    swapchainInfo.imageFormat = selectedFormat.format;
    swapchainInfo.imageColorSpace = selectedFormat.colorSpace;
    swapchainInfo.imageExtent = extent;
    swapchainInfo.imageArrayLayers = 1;
    swapchainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (graphicsFamily != presentFamily) {
        swapchainInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        swapchainInfo.queueFamilyIndexCount = 2;
        swapchainInfo.pQueueFamilyIndices = queueFamilies;
    } else {
        swapchainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    swapchainInfo.preTransform = capabilities.currentTransform;
    swapchainInfo.compositeAlpha = compositeAlpha;
    swapchainInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swapchainInfo.clipped = VK_TRUE;
    swapchainInfo.oldSwapchain = VK_NULL_HANDLE;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    result = createSwapchain(device, &swapchainInfo, nullptr, &swapchain);
    if (result != VK_SUCCESS || swapchain == VK_NULL_HANDLE) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkCreateSwapchainKHR failed with VkResult " + std::to_string(result) + ".");
        return nullptr;
    }

    std::uint32_t actualImageCount = 0;
    result = getSwapchainImages(device, swapchain, &actualImageCount, nullptr);
    if (result != VK_SUCCESS || actualImageCount == 0 || actualImageCount > 64) {
        destroySwapchain(device, swapchain, nullptr);
        throwJava(env, "java/lang/IllegalStateException",
                  "Could not query the Vulkan swapchain image count (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }
    std::vector<VkImage> images(actualImageCount);
    result = getSwapchainImages(device, swapchain, &actualImageCount, images.data());
    if (result != VK_SUCCESS || actualImageCount == 0 || actualImageCount > images.size()) {
        destroySwapchain(device, swapchain, nullptr);
        throwJava(env, "java/lang/IllegalStateException",
                  "Could not enumerate Vulkan swapchain images (VkResult " +
                  std::to_string(result) + ").");
        return nullptr;
    }
    images.resize(actualImageCount);

    std::vector<jlong> values;
    values.reserve(8 + images.size());
    values.push_back(toJavaLong(swapchain));
    values.push_back(static_cast<jlong>(images.size()));
    values.push_back(static_cast<jlong>(extent.width));
    values.push_back(static_cast<jlong>(extent.height));
    values.push_back(static_cast<jlong>(selectedFormat.format));
    values.push_back(static_cast<jlong>(selectedFormat.colorSpace));
    values.push_back(static_cast<jlong>(VK_PRESENT_MODE_FIFO_KHR));
    values.push_back(static_cast<jlong>(swapchainInfo.imageUsage));
    for (VkImage image : images) values.push_back(toJavaLong(image));

    jlongArray output = env->NewLongArray(static_cast<jsize>(values.size()));
    if (!output) {
        destroySwapchain(device, swapchain, nullptr);
        return nullptr;
    }
    env->SetLongArrayRegion(output, 0, static_cast<jsize>(values.size()), values.data());
    if (env->ExceptionCheck()) {
        destroySwapchain(device, swapchain, nullptr);
        return nullptr;
    }
    return output;
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyVulkanSwapchainProbe(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawDevice, jlong rawSwapchain) {
    if (!ensureApi(env)) return;
    if (rawInstance == 0 || rawDevice == 0 || rawSwapchain == 0) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "VkInstance, VkDevice, and VkSwapchainKHR handles are required for cleanup.");
        return;
    }

    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkDevice device = fromJavaLong<VkDevice>(rawDevice);
    const VkSwapchainKHR swapchain = fromJavaLong<VkSwapchainKHR>(rawSwapchain);
    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return;
    const auto getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(instance, "vkGetDeviceProcAddr"));
    if (!getDeviceProcAddr) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkGetDeviceProcAddr is unavailable during swapchain cleanup.");
        return;
    }
    const auto destroySwapchain = reinterpret_cast<PFN_vkDestroySwapchainKHR>(
        getDeviceProcAddr(device, "vkDestroySwapchainKHR"));
    if (!destroySwapchain) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkDestroySwapchainKHR is unavailable during swapchain cleanup.");
        return;
    }
    destroySwapchain(device, swapchain, nullptr);
}

JNIEXPORT jstring JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDescribePhysicalDevice(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawPhysicalDevice) {
    if (!ensureApi(env)) return nullptr;
    if (rawInstance == 0 || rawPhysicalDevice == 0) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "VkInstance and VkPhysicalDevice handles must be non-zero.");
        return nullptr;
    }

    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkPhysicalDevice physicalDevice =
        fromJavaLong<VkPhysicalDevice>(rawPhysicalDevice);
    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return nullptr;

    const auto getProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        getProcAddr(instance, "vkGetPhysicalDeviceProperties"));
    if (!getProperties) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkGetPhysicalDeviceProperties is unavailable.");
        return nullptr;
    }

    VkPhysicalDeviceProperties properties{};
    getProperties(physicalDevice, &properties);

    const char *deviceType = "OTHER";
    switch (properties.deviceType) {
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: deviceType = "INTEGRATED_GPU"; break;
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: deviceType = "DISCRETE_GPU"; break;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: deviceType = "VIRTUAL_GPU"; break;
        case VK_PHYSICAL_DEVICE_TYPE_CPU: deviceType = "CPU"; break;
        default: break;
    }

    std::ostringstream description;
    description << properties.deviceName
                << " | type=" << deviceType
                << " | vendor=0x" << std::hex << properties.vendorID
                << " | device=0x" << properties.deviceID
                << " | driver=0x" << properties.driverVersion
                << std::dec
                << " | Vulkan=" << VK_VERSION_MAJOR(properties.apiVersion)
                << "." << VK_VERSION_MINOR(properties.apiVersion)
                << "." << VK_VERSION_PATCH(properties.apiVersion);
    return env->NewStringUTF(description.str().c_str());
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyVulkanDeviceProbe(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawDevice) {
    if (!ensureApi(env)) return;
    if (rawInstance == 0 || rawDevice == 0) {
        if (rawInstance != 0 || rawDevice != 0) {
            throwJava(env, "java/lang/IllegalArgumentException",
                      "Both VkInstance and VkDevice handles are required for device cleanup.");
        }
        return;
    }

    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkDevice device = fromJavaLong<VkDevice>(rawDevice);
    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return;

    const auto getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(instance, "vkGetDeviceProcAddr"));
    if (!getDeviceProcAddr) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkGetDeviceProcAddr is unavailable during device cleanup.");
        return;
    }

    const auto destroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(
        getDeviceProcAddr(device, "vkDestroyDevice"));
    if (!destroyDevice) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkDestroyDevice is unavailable during device cleanup.");
        return;
    }
    destroyDevice(device, nullptr);
}

} // extern "C"

extern "C" {

JNIEXPORT jlongArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateVulkanImageViews(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawDevice, jint rawFormat,
    jlongArray rawImages) {
    if (!ensureApi(env)) return nullptr;
    if (rawInstance == 0 || rawDevice == 0 || rawFormat <= 0 || rawImages == nullptr) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "A valid Vulkan instance, device, format, and image array are required.");
        return nullptr;
    }

    const jsize count = env->GetArrayLength(rawImages);
    if (count <= 0 || count > 64) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "The Vulkan image-view probe accepts between 1 and 64 images.");
        return nullptr;
    }

    std::vector<jlong> imageValues(static_cast<std::size_t>(count));
    env->GetLongArrayRegion(rawImages, 0, count, imageValues.data());
    if (env->ExceptionCheck()) return nullptr;

    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return nullptr;
    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkDevice device = fromJavaLong<VkDevice>(rawDevice);
    const auto getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(instance, "vkGetDeviceProcAddr"));
    if (!getDeviceProcAddr) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Vulkan loader did not expose vkGetDeviceProcAddr.");
        return nullptr;
    }

    const auto createImageView = reinterpret_cast<PFN_vkCreateImageView>(
        getDeviceProcAddr(device, "vkCreateImageView"));
    const auto destroyImageView = reinterpret_cast<PFN_vkDestroyImageView>(
        getDeviceProcAddr(device, "vkDestroyImageView"));
    if (!createImageView || !destroyImageView) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Vulkan image-view entry points are unavailable.");
        return nullptr;
    }

    std::vector<VkImageView> views;
    views.reserve(static_cast<std::size_t>(count));
    for (jlong rawImage : imageValues) {
        if (rawImage == 0) {
            for (VkImageView view : views) destroyImageView(device, view, nullptr);
            throwJava(env, "java/lang/IllegalArgumentException",
                      "The swapchain image array contains a null VkImage.");
            return nullptr;
        }

        VkImageViewCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        info.image = fromJavaLong<VkImage>(rawImage);
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = static_cast<VkFormat>(rawFormat);
        info.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        info.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        info.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        info.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        info.subresourceRange.baseMipLevel = 0;
        info.subresourceRange.levelCount = 1;
        info.subresourceRange.baseArrayLayer = 0;
        info.subresourceRange.layerCount = 1;

        VkImageView view = VK_NULL_HANDLE;
        const VkResult result = createImageView(device, &info, nullptr, &view);
        if (result != VK_SUCCESS || view == VK_NULL_HANDLE) {
            for (VkImageView created : views) destroyImageView(device, created, nullptr);
            throwJava(env, "java/lang/IllegalStateException",
                      "vkCreateImageView failed with VkResult " + std::to_string(result) + ".");
            return nullptr;
        }
        views.push_back(view);
    }

    std::vector<jlong> outputValues;
    outputValues.reserve(views.size());
    for (VkImageView view : views) outputValues.push_back(toJavaLong(view));

    jlongArray output = env->NewLongArray(static_cast<jsize>(outputValues.size()));
    if (!output) {
        for (VkImageView view : views) destroyImageView(device, view, nullptr);
        return nullptr;
    }
    env->SetLongArrayRegion(output, 0, static_cast<jsize>(outputValues.size()), outputValues.data());
    if (env->ExceptionCheck()) {
        for (VkImageView view : views) destroyImageView(device, view, nullptr);
        return nullptr;
    }
    return output;
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyVulkanImageViews(
    JNIEnv *env, jclass, jlong rawInstance, jlong rawDevice, jlongArray rawViews) {
    if (!ensureApi(env) || rawInstance == 0 || rawDevice == 0 || rawViews == nullptr) return;

    const jsize count = env->GetArrayLength(rawViews);
    if (count <= 0 || count > 64) return;
    std::vector<jlong> values(static_cast<std::size_t>(count));
    env->GetLongArrayRegion(rawViews, 0, count, values.data());
    if (env->ExceptionCheck()) return;

    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) return;
    const VkInstance instance = fromJavaLong<VkInstance>(rawInstance);
    const VkDevice device = fromJavaLong<VkDevice>(rawDevice);
    const auto getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(instance, "vkGetDeviceProcAddr"));
    if (!getDeviceProcAddr) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Vulkan loader did not expose vkGetDeviceProcAddr while destroying image views.");
        return;
    }
    const auto destroyImageView = reinterpret_cast<PFN_vkDestroyImageView>(
        getDeviceProcAddr(device, "vkDestroyImageView"));
    if (!destroyImageView) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkDestroyImageView is unavailable.");
        return;
    }
    for (jlong rawView : values) {
        if (rawView != 0) destroyImageView(device, fromJavaLong<VkImageView>(rawView), nullptr);
    }
}

} // extern "C"


namespace {
struct GpuUploadSession {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memoryProperties{};
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t queueFamily = 0;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkBuffer vertexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory vertexMemory = VK_NULL_HANDLE;
    VkBuffer indexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory indexMemory = VK_NULL_HANDLE;
    VkDeviceSize vertexBufferBytes = 0;
    VkDeviceSize indexBufferBytes = 0;

    VkImage colorImage = VK_NULL_HANDLE;
    VkDeviceMemory colorMemory = VK_NULL_HANDLE;
    VkImageView colorView = VK_NULL_HANDLE;
    VkImage depthImage = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline graphicsPipeline = VK_NULL_HANDLE;
    VkBuffer readbackBuffer = VK_NULL_HANDLE;
    VkDeviceMemory readbackMemory = VK_NULL_HANDLE;
    VkDeviceSize readbackAllocationSize = 0;
    VkMemoryPropertyFlags readbackMemoryFlags = 0;
    std::uint32_t renderWidth = 0;
    std::uint32_t renderHeight = 0;

    PFN_vkDestroyInstance destroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices enumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties getPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties getQueueFamilyProperties = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties getPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkGetPhysicalDeviceFormatProperties getPhysicalDeviceFormatProperties = nullptr;
    PFN_vkCreateDevice createDevice = nullptr;
    PFN_vkGetDeviceProcAddr getDeviceProcAddr = nullptr;

    PFN_vkDestroyDevice destroyDevice = nullptr;
    PFN_vkDeviceWaitIdle deviceWaitIdle = nullptr;
    PFN_vkGetDeviceQueue getDeviceQueue = nullptr;
    PFN_vkCreateBuffer createBuffer = nullptr;
    PFN_vkDestroyBuffer destroyBuffer = nullptr;
    PFN_vkGetBufferMemoryRequirements getBufferMemoryRequirements = nullptr;
    PFN_vkAllocateMemory allocateMemory = nullptr;
    PFN_vkFreeMemory freeMemory = nullptr;
    PFN_vkBindBufferMemory bindBufferMemory = nullptr;
    PFN_vkMapMemory mapMemory = nullptr;
    PFN_vkUnmapMemory unmapMemory = nullptr;
    PFN_vkFlushMappedMemoryRanges flushMappedMemoryRanges = nullptr;
    PFN_vkCreateCommandPool createCommandPool = nullptr;
    PFN_vkDestroyCommandPool destroyCommandPool = nullptr;
    PFN_vkAllocateCommandBuffers allocateCommandBuffers = nullptr;
    PFN_vkFreeCommandBuffers freeCommandBuffers = nullptr;
    PFN_vkBeginCommandBuffer beginCommandBuffer = nullptr;
    PFN_vkEndCommandBuffer endCommandBuffer = nullptr;
    PFN_vkCmdCopyBuffer cmdCopyBuffer = nullptr;
    PFN_vkCmdPipelineBarrier cmdPipelineBarrier = nullptr;
    PFN_vkQueueSubmit queueSubmit = nullptr;
    PFN_vkQueueWaitIdle queueWaitIdle = nullptr;
    PFN_vkCreateImage createImage = nullptr;
    PFN_vkDestroyImage destroyImage = nullptr;
    PFN_vkGetImageMemoryRequirements getImageMemoryRequirements = nullptr;
    PFN_vkBindImageMemory bindImageMemory = nullptr;
    PFN_vkCreateImageView createImageView = nullptr;
    PFN_vkDestroyImageView destroyImageView = nullptr;
    PFN_vkCreateRenderPass createRenderPass = nullptr;
    PFN_vkDestroyRenderPass destroyRenderPass = nullptr;
    PFN_vkCreateFramebuffer createFramebuffer = nullptr;
    PFN_vkDestroyFramebuffer destroyFramebuffer = nullptr;
    PFN_vkCreateShaderModule createShaderModule = nullptr;
    PFN_vkDestroyShaderModule destroyShaderModule = nullptr;
    PFN_vkCreatePipelineLayout createPipelineLayout = nullptr;
    PFN_vkDestroyPipelineLayout destroyPipelineLayout = nullptr;
    PFN_vkCreateGraphicsPipelines createGraphicsPipelines = nullptr;
    PFN_vkDestroyPipeline destroyPipeline = nullptr;
    PFN_vkCmdBeginRenderPass cmdBeginRenderPass = nullptr;
    PFN_vkCmdEndRenderPass cmdEndRenderPass = nullptr;
    PFN_vkCmdBindPipeline cmdBindPipeline = nullptr;
    PFN_vkCmdBindVertexBuffers cmdBindVertexBuffers = nullptr;
    PFN_vkCmdBindIndexBuffer cmdBindIndexBuffer = nullptr;
    PFN_vkCmdPushConstants cmdPushConstants = nullptr;
    PFN_vkCmdDrawIndexed cmdDrawIndexed = nullptr;
    PFN_vkCmdCopyImageToBuffer cmdCopyImageToBuffer = nullptr;
    PFN_vkInvalidateMappedMemoryRanges invalidateMappedMemoryRanges = nullptr;
};
void destroyOffscreenResources(GpuUploadSession *session);


void destroyGpuBuffer(
    GpuUploadSession *session, VkBuffer buffer, VkDeviceMemory memory
) {
    if (!session || session->device == VK_NULL_HANDLE) return;
    if (buffer != VK_NULL_HANDLE && session->destroyBuffer) {
        session->destroyBuffer(session->device, buffer, nullptr);
    }
    if (memory != VK_NULL_HANDLE && session->freeMemory) {
        session->freeMemory(session->device, memory, nullptr);
    }
}

void releaseGpuUploadSession(GpuUploadSession *session) {
    if (!session) return;
    if (session->device != VK_NULL_HANDLE && session->deviceWaitIdle) {
        session->deviceWaitIdle(session->device);
    }
    destroyOffscreenResources(session);
    destroyGpuBuffer(session, session->vertexBuffer, session->vertexMemory);
    destroyGpuBuffer(session, session->indexBuffer, session->indexMemory);
    session->vertexBuffer = VK_NULL_HANDLE;
    session->vertexMemory = VK_NULL_HANDLE;
    session->indexBuffer = VK_NULL_HANDLE;
    session->indexMemory = VK_NULL_HANDLE;

    if (session->device != VK_NULL_HANDLE && session->commandPool != VK_NULL_HANDLE
        && session->destroyCommandPool) {
        session->destroyCommandPool(session->device, session->commandPool, nullptr);
    }
    if (session->device != VK_NULL_HANDLE && session->destroyDevice) {
        session->destroyDevice(session->device, nullptr);
    }
    if (session->instance != VK_NULL_HANDLE && session->destroyInstance) {
        session->destroyInstance(session->instance, nullptr);
    }
    delete session;
}

bool loadGpuDeviceFunctions(GpuUploadSession *session, std::string &error) {
#define LOAD_GPU_FN(member, type, symbol) \
    session->member = reinterpret_cast<type>(session->getDeviceProcAddr(session->device, symbol)); \
    if (!session->member) { error = std::string("Vulkan device entry point unavailable: ") + symbol; return false; }

    LOAD_GPU_FN(destroyDevice, PFN_vkDestroyDevice, "vkDestroyDevice")
    LOAD_GPU_FN(deviceWaitIdle, PFN_vkDeviceWaitIdle, "vkDeviceWaitIdle")
    LOAD_GPU_FN(getDeviceQueue, PFN_vkGetDeviceQueue, "vkGetDeviceQueue")
    LOAD_GPU_FN(createBuffer, PFN_vkCreateBuffer, "vkCreateBuffer")
    LOAD_GPU_FN(destroyBuffer, PFN_vkDestroyBuffer, "vkDestroyBuffer")
    LOAD_GPU_FN(getBufferMemoryRequirements, PFN_vkGetBufferMemoryRequirements, "vkGetBufferMemoryRequirements")
    LOAD_GPU_FN(allocateMemory, PFN_vkAllocateMemory, "vkAllocateMemory")
    LOAD_GPU_FN(freeMemory, PFN_vkFreeMemory, "vkFreeMemory")
    LOAD_GPU_FN(bindBufferMemory, PFN_vkBindBufferMemory, "vkBindBufferMemory")
    LOAD_GPU_FN(mapMemory, PFN_vkMapMemory, "vkMapMemory")
    LOAD_GPU_FN(unmapMemory, PFN_vkUnmapMemory, "vkUnmapMemory")
    LOAD_GPU_FN(flushMappedMemoryRanges, PFN_vkFlushMappedMemoryRanges, "vkFlushMappedMemoryRanges")
    LOAD_GPU_FN(createCommandPool, PFN_vkCreateCommandPool, "vkCreateCommandPool")
    LOAD_GPU_FN(destroyCommandPool, PFN_vkDestroyCommandPool, "vkDestroyCommandPool")
    LOAD_GPU_FN(allocateCommandBuffers, PFN_vkAllocateCommandBuffers, "vkAllocateCommandBuffers")
    LOAD_GPU_FN(freeCommandBuffers, PFN_vkFreeCommandBuffers, "vkFreeCommandBuffers")
    LOAD_GPU_FN(beginCommandBuffer, PFN_vkBeginCommandBuffer, "vkBeginCommandBuffer")
    LOAD_GPU_FN(endCommandBuffer, PFN_vkEndCommandBuffer, "vkEndCommandBuffer")
    LOAD_GPU_FN(cmdCopyBuffer, PFN_vkCmdCopyBuffer, "vkCmdCopyBuffer")
    LOAD_GPU_FN(cmdPipelineBarrier, PFN_vkCmdPipelineBarrier, "vkCmdPipelineBarrier")
    LOAD_GPU_FN(queueSubmit, PFN_vkQueueSubmit, "vkQueueSubmit")
    LOAD_GPU_FN(queueWaitIdle, PFN_vkQueueWaitIdle, "vkQueueWaitIdle")
    LOAD_GPU_FN(createImage, PFN_vkCreateImage, "vkCreateImage")
    LOAD_GPU_FN(destroyImage, PFN_vkDestroyImage, "vkDestroyImage")
    LOAD_GPU_FN(getImageMemoryRequirements, PFN_vkGetImageMemoryRequirements, "vkGetImageMemoryRequirements")
    LOAD_GPU_FN(bindImageMemory, PFN_vkBindImageMemory, "vkBindImageMemory")
    LOAD_GPU_FN(createImageView, PFN_vkCreateImageView, "vkCreateImageView")
    LOAD_GPU_FN(destroyImageView, PFN_vkDestroyImageView, "vkDestroyImageView")
    LOAD_GPU_FN(createRenderPass, PFN_vkCreateRenderPass, "vkCreateRenderPass")
    LOAD_GPU_FN(destroyRenderPass, PFN_vkDestroyRenderPass, "vkDestroyRenderPass")
    LOAD_GPU_FN(createFramebuffer, PFN_vkCreateFramebuffer, "vkCreateFramebuffer")
    LOAD_GPU_FN(destroyFramebuffer, PFN_vkDestroyFramebuffer, "vkDestroyFramebuffer")
    LOAD_GPU_FN(createShaderModule, PFN_vkCreateShaderModule, "vkCreateShaderModule")
    LOAD_GPU_FN(destroyShaderModule, PFN_vkDestroyShaderModule, "vkDestroyShaderModule")
    LOAD_GPU_FN(createPipelineLayout, PFN_vkCreatePipelineLayout, "vkCreatePipelineLayout")
    LOAD_GPU_FN(destroyPipelineLayout, PFN_vkDestroyPipelineLayout, "vkDestroyPipelineLayout")
    LOAD_GPU_FN(createGraphicsPipelines, PFN_vkCreateGraphicsPipelines, "vkCreateGraphicsPipelines")
    LOAD_GPU_FN(destroyPipeline, PFN_vkDestroyPipeline, "vkDestroyPipeline")
    LOAD_GPU_FN(cmdBeginRenderPass, PFN_vkCmdBeginRenderPass, "vkCmdBeginRenderPass")
    LOAD_GPU_FN(cmdEndRenderPass, PFN_vkCmdEndRenderPass, "vkCmdEndRenderPass")
    LOAD_GPU_FN(cmdBindPipeline, PFN_vkCmdBindPipeline, "vkCmdBindPipeline")
    LOAD_GPU_FN(cmdBindVertexBuffers, PFN_vkCmdBindVertexBuffers, "vkCmdBindVertexBuffers")
    LOAD_GPU_FN(cmdBindIndexBuffer, PFN_vkCmdBindIndexBuffer, "vkCmdBindIndexBuffer")
    LOAD_GPU_FN(cmdPushConstants, PFN_vkCmdPushConstants, "vkCmdPushConstants")
    LOAD_GPU_FN(cmdDrawIndexed, PFN_vkCmdDrawIndexed, "vkCmdDrawIndexed")
    LOAD_GPU_FN(cmdCopyImageToBuffer, PFN_vkCmdCopyImageToBuffer, "vkCmdCopyImageToBuffer")
    LOAD_GPU_FN(invalidateMappedMemoryRanges, PFN_vkInvalidateMappedMemoryRanges, "vkInvalidateMappedMemoryRanges")
#undef LOAD_GPU_FN
    return true;
}

bool findGpuMemoryType(
    const GpuUploadSession *session, std::uint32_t typeBits,
    VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred,
    std::uint32_t &selectedIndex, VkMemoryPropertyFlags &selectedFlags
) {
    int bestScore = -1;
    for (std::uint32_t index = 0; index < session->memoryProperties.memoryTypeCount; ++index) {
        if ((typeBits & (1U << index)) == 0) continue;
        const VkMemoryPropertyFlags flags = session->memoryProperties.memoryTypes[index].propertyFlags;
        if ((flags & required) != required) continue;
        int score = 0;
        if ((flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) != 0) score += 4;
        if ((flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0) score += 2;
        if ((flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) != 0) score += 1;
        if ((flags & preferred) == preferred) score += 8;
        if (score > bestScore) {
            bestScore = score;
            selectedIndex = index;
            selectedFlags = flags;
        }
    }
    return bestScore >= 0;
}

bool createAndUploadDeviceBuffer(
    GpuUploadSession *session,
    const std::uint8_t *source, VkDeviceSize size,
    VkBufferUsageFlags finalUsage,
    VkBuffer &destinationBuffer, VkDeviceMemory &destinationMemory,
    std::string &error
) {
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    VkBuffer newBuffer = VK_NULL_HANDLE;
    VkDeviceMemory newMemory = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;

    auto cleanup = [&]() {
        if (commandBuffer != VK_NULL_HANDLE) {
            session->freeCommandBuffers(session->device, session->commandPool, 1, &commandBuffer);
        }
        destroyGpuBuffer(session, stagingBuffer, stagingMemory);
        destroyGpuBuffer(session, newBuffer, newMemory);
    };

    VkBufferCreateInfo stagingInfo{};
    stagingInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    stagingInfo.size = size;
    stagingInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    stagingInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkResult result = session->createBuffer(session->device, &stagingInfo, nullptr, &stagingBuffer);
    if (result != VK_SUCCESS || stagingBuffer == VK_NULL_HANDLE) {
        error = "vkCreateBuffer for staging data failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    VkMemoryRequirements stagingRequirements{};
    session->getBufferMemoryRequirements(session->device, stagingBuffer, &stagingRequirements);
    std::uint32_t stagingType = 0;
    VkMemoryPropertyFlags stagingFlags = 0;
    if (!findGpuMemoryType(session, stagingRequirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
            stagingType, stagingFlags)) {
        error = "No host-visible Vulkan memory type is available for upload staging.";
        cleanup();
        return false;
    }

    VkMemoryAllocateInfo stagingAllocation{};
    stagingAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    stagingAllocation.allocationSize = stagingRequirements.size;
    stagingAllocation.memoryTypeIndex = stagingType;
    result = session->allocateMemory(session->device, &stagingAllocation, nullptr, &stagingMemory);
    if (result != VK_SUCCESS || stagingMemory == VK_NULL_HANDLE) {
        error = "vkAllocateMemory for staging data failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }
    result = session->bindBufferMemory(session->device, stagingBuffer, stagingMemory, 0);
    if (result != VK_SUCCESS) {
        error = "vkBindBufferMemory for staging data failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    void *mapped = nullptr;
    result = session->mapMemory(session->device, stagingMemory, 0, VK_WHOLE_SIZE, 0, &mapped);
    if (result != VK_SUCCESS || mapped == nullptr) {
        error = "vkMapMemory for staging data failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }
    std::memcpy(mapped, source, static_cast<std::size_t>(size));
    if ((stagingFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0) {
        VkMappedMemoryRange range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = stagingMemory;
        range.offset = 0;
        range.size = VK_WHOLE_SIZE;
        result = session->flushMappedMemoryRanges(session->device, 1, &range);
    } else {
        result = VK_SUCCESS;
    }
    session->unmapMemory(session->device, stagingMemory);
    if (result != VK_SUCCESS) {
        error = "vkFlushMappedMemoryRanges for staging data failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    VkBufferCreateInfo destinationInfo{};
    destinationInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    destinationInfo.size = size;
    destinationInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | finalUsage;
    destinationInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    result = session->createBuffer(session->device, &destinationInfo, nullptr, &newBuffer);
    if (result != VK_SUCCESS || newBuffer == VK_NULL_HANDLE) {
        error = "vkCreateBuffer for device-local geometry failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    VkMemoryRequirements destinationRequirements{};
    session->getBufferMemoryRequirements(session->device, newBuffer, &destinationRequirements);
    std::uint32_t destinationType = 0;
    VkMemoryPropertyFlags destinationFlags = 0;
    if (!findGpuMemoryType(session, destinationRequirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            destinationType, destinationFlags)
        && !findGpuMemoryType(session, destinationRequirements.memoryTypeBits,
            0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, destinationType, destinationFlags)) {
        error = "No compatible Vulkan memory type is available for the geometry buffer.";
        cleanup();
        return false;
    }

    VkMemoryAllocateInfo destinationAllocation{};
    destinationAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    destinationAllocation.allocationSize = destinationRequirements.size;
    destinationAllocation.memoryTypeIndex = destinationType;
    result = session->allocateMemory(session->device, &destinationAllocation, nullptr, &newMemory);
    if (result != VK_SUCCESS || newMemory == VK_NULL_HANDLE) {
        error = "vkAllocateMemory for device-local geometry failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }
    result = session->bindBufferMemory(session->device, newBuffer, newMemory, 0);
    if (result != VK_SUCCESS) {
        error = "vkBindBufferMemory for device-local geometry failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    VkCommandBufferAllocateInfo commandAllocation{};
    commandAllocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commandAllocation.commandPool = session->commandPool;
    commandAllocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandAllocation.commandBufferCount = 1;
    result = session->allocateCommandBuffers(session->device, &commandAllocation, &commandBuffer);
    if (result != VK_SUCCESS || commandBuffer == VK_NULL_HANDLE) {
        error = "vkAllocateCommandBuffers for geometry upload failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = session->beginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        error = "vkBeginCommandBuffer for geometry upload failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    VkBufferCopy copyRegion{};
    copyRegion.size = size;
    session->cmdCopyBuffer(commandBuffer, stagingBuffer, newBuffer, 1, &copyRegion);

    VkBufferMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = (finalUsage & VK_BUFFER_USAGE_INDEX_BUFFER_BIT) != 0
        ? VK_ACCESS_INDEX_READ_BIT : VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = newBuffer;
    barrier.offset = 0;
    barrier.size = size;
    session->cmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
        0, 0, nullptr, 1, &barrier, 0, nullptr
    );

    result = session->endCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        error = "vkEndCommandBuffer for geometry upload failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    result = session->queueSubmit(session->queue, 1, &submitInfo, VK_NULL_HANDLE);
    if (result == VK_SUCCESS) result = session->queueWaitIdle(session->queue);
    if (result != VK_SUCCESS) {
        error = "Vulkan queue submission for geometry upload failed with VkResult " + std::to_string(result) + ".";
        cleanup();
        return false;
    }

    session->freeCommandBuffers(session->device, session->commandPool, 1, &commandBuffer);
    commandBuffer = VK_NULL_HANDLE;
    destroyGpuBuffer(session, stagingBuffer, stagingMemory);
    stagingBuffer = VK_NULL_HANDLE;
    stagingMemory = VK_NULL_HANDLE;

    destinationBuffer = newBuffer;
    destinationMemory = newMemory;
    return true;
}

void destroyOffscreenResources(GpuUploadSession *session) {
    if (!session || session->device == VK_NULL_HANDLE) return;
    if (session->graphicsPipeline != VK_NULL_HANDLE && session->destroyPipeline) {
        session->destroyPipeline(session->device, session->graphicsPipeline, nullptr);
    }
    session->graphicsPipeline = VK_NULL_HANDLE;
    if (session->pipelineLayout != VK_NULL_HANDLE && session->destroyPipelineLayout) {
        session->destroyPipelineLayout(session->device, session->pipelineLayout, nullptr);
    }
    session->pipelineLayout = VK_NULL_HANDLE;
    if (session->framebuffer != VK_NULL_HANDLE && session->destroyFramebuffer) {
        session->destroyFramebuffer(session->device, session->framebuffer, nullptr);
    }
    session->framebuffer = VK_NULL_HANDLE;
    if (session->renderPass != VK_NULL_HANDLE && session->destroyRenderPass) {
        session->destroyRenderPass(session->device, session->renderPass, nullptr);
    }
    session->renderPass = VK_NULL_HANDLE;
    if (session->colorView != VK_NULL_HANDLE && session->destroyImageView) {
        session->destroyImageView(session->device, session->colorView, nullptr);
    }
    session->colorView = VK_NULL_HANDLE;
    if (session->colorImage != VK_NULL_HANDLE && session->destroyImage) {
        session->destroyImage(session->device, session->colorImage, nullptr);
    }
    session->colorImage = VK_NULL_HANDLE;
    if (session->colorMemory != VK_NULL_HANDLE && session->freeMemory) {
        session->freeMemory(session->device, session->colorMemory, nullptr);
    }
    session->colorMemory = VK_NULL_HANDLE;
    if (session->depthView != VK_NULL_HANDLE && session->destroyImageView) {
        session->destroyImageView(session->device, session->depthView, nullptr);
    }
    session->depthView = VK_NULL_HANDLE;
    if (session->depthImage != VK_NULL_HANDLE && session->destroyImage) {
        session->destroyImage(session->device, session->depthImage, nullptr);
    }
    session->depthImage = VK_NULL_HANDLE;
    if (session->depthMemory != VK_NULL_HANDLE && session->freeMemory) {
        session->freeMemory(session->device, session->depthMemory, nullptr);
    }
    session->depthMemory = VK_NULL_HANDLE;
    session->depthFormat = VK_FORMAT_UNDEFINED;
    if (session->readbackBuffer != VK_NULL_HANDLE && session->destroyBuffer) {
        session->destroyBuffer(session->device, session->readbackBuffer, nullptr);
    }
    session->readbackBuffer = VK_NULL_HANDLE;
    if (session->readbackMemory != VK_NULL_HANDLE && session->freeMemory) {
        session->freeMemory(session->device, session->readbackMemory, nullptr);
    }
    session->readbackMemory = VK_NULL_HANDLE;
    session->readbackAllocationSize = 0;
    session->readbackMemoryFlags = 0;
    session->renderWidth = 0;
    session->renderHeight = 0;
}

bool initializeOffscreenGraphicsPipeline(
    GpuUploadSession *session,
    const std::uint32_t *vertexCode, std::size_t vertexBytes,
    const std::uint32_t *fragmentCode, std::size_t fragmentBytes,
    std::uint32_t width, std::uint32_t height,
    std::string &error
) {
    if (!session || session->device == VK_NULL_HANDLE) {
        error = "The headless Vulkan upload session is not ready.";
        return false;
    }
    if (session->graphicsPipeline != VK_NULL_HANDLE) {
        if (session->renderWidth == width && session->renderHeight == height) return true;
        error = "The offscreen graphics pipeline already exists with different dimensions.";
        return false;
    }
    if (!vertexCode || !fragmentCode || vertexBytes < 20 || fragmentBytes < 20
        || (vertexBytes % 4) != 0 || (fragmentBytes % 4) != 0
        || width == 0 || height == 0 || width > 2048 || height > 2048) {
        error = "Invalid SPIR-V shader data or offscreen target dimensions.";
        return false;
    }

    auto fail = [&](const std::string &message) {
        error = message;
        destroyOffscreenResources(session);
        return false;
    };

    session->renderWidth = width;
    session->renderHeight = height;

    const VkFormat depthCandidates[] = {
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D24_UNORM_S8_UINT,
        VK_FORMAT_D16_UNORM
    };
    for (VkFormat candidate : depthCandidates) {
        VkFormatProperties formatProperties{};
        session->getPhysicalDeviceFormatProperties(
            session->physicalDevice, candidate, &formatProperties);
        if ((formatProperties.optimalTilingFeatures
                & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
            session->depthFormat = candidate;
            break;
        }
    }
    if (session->depthFormat == VK_FORMAT_UNDEFINED) {
        return fail("The selected Vulkan GPU exposes no supported optimal-tiling depth attachment format.");
    }

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageInfo.extent = {width, height, 1};
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult result = session->createImage(session->device, &imageInfo, nullptr, &session->colorImage);
    if (result != VK_SUCCESS || session->colorImage == VK_NULL_HANDLE) {
        return fail("vkCreateImage for the offscreen color target failed with VkResult " + std::to_string(result) + ".");
    }

    VkMemoryRequirements imageRequirements{};
    session->getImageMemoryRequirements(session->device, session->colorImage, &imageRequirements);
    std::uint32_t imageMemoryType = 0;
    VkMemoryPropertyFlags imageMemoryFlags = 0;
    if (!findGpuMemoryType(session, imageRequirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            imageMemoryType, imageMemoryFlags)) {
        return fail("No device-local Vulkan memory type is available for the offscreen color target.");
    }
    VkMemoryAllocateInfo imageAllocation{};
    imageAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    imageAllocation.allocationSize = imageRequirements.size;
    imageAllocation.memoryTypeIndex = imageMemoryType;
    result = session->allocateMemory(session->device, &imageAllocation, nullptr, &session->colorMemory);
    if (result != VK_SUCCESS || session->colorMemory == VK_NULL_HANDLE) {
        return fail("vkAllocateMemory for the offscreen color target failed with VkResult " + std::to_string(result) + ".");
    }
    result = session->bindImageMemory(session->device, session->colorImage, session->colorMemory, 0);
    if (result != VK_SUCCESS) {
        return fail("vkBindImageMemory for the offscreen color target failed with VkResult " + std::to_string(result) + ".");
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = session->colorImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                           VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    result = session->createImageView(session->device, &viewInfo, nullptr, &session->colorView);
    if (result != VK_SUCCESS || session->colorView == VK_NULL_HANDLE) {
        return fail("vkCreateImageView for the offscreen color target failed with VkResult " + std::to_string(result) + ".");
    }

    VkImageCreateInfo depthImageInfo{};
    depthImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    depthImageInfo.imageType = VK_IMAGE_TYPE_2D;
    depthImageInfo.format = session->depthFormat;
    depthImageInfo.extent = {width, height, 1};
    depthImageInfo.mipLevels = 1;
    depthImageInfo.arrayLayers = 1;
    depthImageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    depthImageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    depthImageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    depthImageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    depthImageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    result = session->createImage(
        session->device, &depthImageInfo, nullptr, &session->depthImage);
    if (result != VK_SUCCESS || session->depthImage == VK_NULL_HANDLE) {
        return fail("vkCreateImage for the offscreen depth target failed with VkResult " + std::to_string(result) + ".");
    }

    VkMemoryRequirements depthRequirements{};
    session->getImageMemoryRequirements(session->device, session->depthImage, &depthRequirements);
    std::uint32_t depthMemoryType = 0;
    VkMemoryPropertyFlags depthMemoryFlags = 0;
    if (!findGpuMemoryType(session, depthRequirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            depthMemoryType, depthMemoryFlags)) {
        return fail("No device-local Vulkan memory type is available for the offscreen depth target.");
    }
    VkMemoryAllocateInfo depthAllocation{};
    depthAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    depthAllocation.allocationSize = depthRequirements.size;
    depthAllocation.memoryTypeIndex = depthMemoryType;
    result = session->allocateMemory(
        session->device, &depthAllocation, nullptr, &session->depthMemory);
    if (result != VK_SUCCESS || session->depthMemory == VK_NULL_HANDLE) {
        return fail("vkAllocateMemory for the offscreen depth target failed with VkResult " + std::to_string(result) + ".");
    }
    result = session->bindImageMemory(
        session->device, session->depthImage, session->depthMemory, 0);
    if (result != VK_SUCCESS) {
        return fail("vkBindImageMemory for the offscreen depth target failed with VkResult " + std::to_string(result) + ".");
    }

    VkImageViewCreateInfo depthViewInfo{};
    depthViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    depthViewInfo.image = session->depthImage;
    depthViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    depthViewInfo.format = session->depthFormat;
    depthViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    depthViewInfo.subresourceRange.baseMipLevel = 0;
    depthViewInfo.subresourceRange.levelCount = 1;
    depthViewInfo.subresourceRange.baseArrayLayer = 0;
    depthViewInfo.subresourceRange.layerCount = 1;
    result = session->createImageView(
        session->device, &depthViewInfo, nullptr, &session->depthView);
    if (result != VK_SUCCESS || session->depthView == VK_NULL_HANDLE) {
        return fail("vkCreateImageView for the offscreen depth target failed with VkResult " + std::to_string(result) + ".");
    }

    VkAttachmentDescription attachments[2]{};
    VkAttachmentDescription &colorAttachment = attachments[0];
    colorAttachment.format = VK_FORMAT_R8G8B8A8_UNORM;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

    VkAttachmentDescription &depthAttachment = attachments[1];
    depthAttachment.format = session->depthFormat;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorReference{};
    colorReference.attachment = 0;
    colorReference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference depthReference{};
    depthReference.attachment = 1;
    depthReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorReference;
    subpass.pDepthStencilAttachment = &depthReference;

    VkSubpassDependency dependencies[2]{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
        | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
        | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
        | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
        | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 2;
    renderPassInfo.pAttachments = attachments;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 2;
    renderPassInfo.pDependencies = dependencies;
    result = session->createRenderPass(session->device, &renderPassInfo, nullptr, &session->renderPass);
    if (result != VK_SUCCESS || session->renderPass == VK_NULL_HANDLE) {
        return fail("vkCreateRenderPass for the offscreen pipeline failed with VkResult " + std::to_string(result) + ".");
    }

    VkImageView framebufferAttachments[] = {session->colorView, session->depthView};
    VkFramebufferCreateInfo framebufferInfo{};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = session->renderPass;
    framebufferInfo.attachmentCount = 2;
    framebufferInfo.pAttachments = framebufferAttachments;
    framebufferInfo.width = width;
    framebufferInfo.height = height;
    framebufferInfo.layers = 1;
    result = session->createFramebuffer(session->device, &framebufferInfo, nullptr, &session->framebuffer);
    if (result != VK_SUCCESS || session->framebuffer == VK_NULL_HANDLE) {
        return fail("vkCreateFramebuffer for the offscreen pipeline failed with VkResult " + std::to_string(result) + ".");
    }

    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkShaderModule fragmentModule = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo shaderInfo{};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = vertexBytes;
    shaderInfo.pCode = vertexCode;
    result = session->createShaderModule(session->device, &shaderInfo, nullptr, &vertexModule);
    if (result != VK_SUCCESS || vertexModule == VK_NULL_HANDLE) {
        return fail("vkCreateShaderModule for the vertex shader failed with VkResult " + std::to_string(result) + ".");
    }
    shaderInfo.codeSize = fragmentBytes;
    shaderInfo.pCode = fragmentCode;
    result = session->createShaderModule(session->device, &shaderInfo, nullptr, &fragmentModule);
    if (result != VK_SUCCESS || fragmentModule == VK_NULL_HANDLE) {
        session->destroyShaderModule(session->device, vertexModule, nullptr);
        return fail("vkCreateShaderModule for the fragment shader failed with VkResult " + std::to_string(result) + ".");
    }

    VkPushConstantRange cameraRange{};
    cameraRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    cameraRange.offset = 0;
    cameraRange.size = sizeof(float) * 16;
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &cameraRange;
    result = session->createPipelineLayout(session->device, &layoutInfo, nullptr, &session->pipelineLayout);
    if (result != VK_SUCCESS || session->pipelineLayout == VK_NULL_HANDLE) {
        session->destroyShaderModule(session->device, fragmentModule, nullptr);
        session->destroyShaderModule(session->device, vertexModule, nullptr);
        return fail("vkCreatePipelineLayout failed with VkResult " + std::to_string(result) + ".");
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = 52;
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attributes[4]{};
    attributes[0] = {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0};
    attributes[1] = {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12};
    attributes[2] = {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24};
    attributes[3] = {3, 0, VK_FORMAT_R32G32_SFLOAT, 40};

    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = 4;
    vertexInput.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {width, height}};
    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = &viewport;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode = VK_CULL_MODE_NONE;
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    depthStencil.depthBoundsTestEnable = VK_FALSE;
    depthStencil.stencilTestEnable = VK_FALSE;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.blendEnable = VK_FALSE;
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
        | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blendState{};
    blendState.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blendState.attachmentCount = 1;
    blendState.pAttachments = &blendAttachment;

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterization;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &blendState;
    pipelineInfo.layout = session->pipelineLayout;
    pipelineInfo.renderPass = session->renderPass;
    pipelineInfo.subpass = 0;
    result = session->createGraphicsPipelines(
        session->device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &session->graphicsPipeline);
    session->destroyShaderModule(session->device, fragmentModule, nullptr);
    session->destroyShaderModule(session->device, vertexModule, nullptr);
    if (result != VK_SUCCESS || session->graphicsPipeline == VK_NULL_HANDLE) {
        return fail("vkCreateGraphicsPipelines failed with VkResult " + std::to_string(result) + ".");
    }

    const VkDeviceSize readbackBytes = static_cast<VkDeviceSize>(width) * height * 4;
    VkBufferCreateInfo readbackInfo{};
    readbackInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    readbackInfo.size = readbackBytes;
    readbackInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    readbackInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    result = session->createBuffer(session->device, &readbackInfo, nullptr, &session->readbackBuffer);
    if (result != VK_SUCCESS || session->readbackBuffer == VK_NULL_HANDLE) {
        return fail("vkCreateBuffer for offscreen pixel readback failed with VkResult " + std::to_string(result) + ".");
    }
    VkMemoryRequirements readbackRequirements{};
    session->getBufferMemoryRequirements(session->device, session->readbackBuffer, &readbackRequirements);
    std::uint32_t readbackType = 0;
    if (!findGpuMemoryType(session, readbackRequirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
            VK_MEMORY_PROPERTY_HOST_CACHED_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            readbackType, session->readbackMemoryFlags)) {
        return fail("No host-visible Vulkan memory type is available for offscreen pixel readback.");
    }
    VkMemoryAllocateInfo readbackAllocation{};
    readbackAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    readbackAllocation.allocationSize = readbackRequirements.size;
    readbackAllocation.memoryTypeIndex = readbackType;
    result = session->allocateMemory(session->device, &readbackAllocation, nullptr, &session->readbackMemory);
    if (result != VK_SUCCESS || session->readbackMemory == VK_NULL_HANDLE) {
        return fail("vkAllocateMemory for offscreen pixel readback failed with VkResult " + std::to_string(result) + ".");
    }
    result = session->bindBufferMemory(session->device, session->readbackBuffer, session->readbackMemory, 0);
    if (result != VK_SUCCESS) {
        return fail("vkBindBufferMemory for offscreen pixel readback failed with VkResult " + std::to_string(result) + ".");
    }
    session->readbackAllocationSize = readbackRequirements.size;
    return true;
}

} // namespace

extern "C" {

JNIEXPORT jlong JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateGpuUploadSession(
    JNIEnv *env, jclass) {
    if (!ensureApi(env)) return 0;
    auto *session = new (std::nothrow) GpuUploadSession{};
    if (!session) {
        throwJava(env, "java/lang/OutOfMemoryError", "Could not allocate the Germano RTX Vulkan upload session.");
        return 0;
    }

    auto fail = [&](const std::string &message) -> jlong {
        releaseGpuUploadSession(session);
        throwJava(env, "java/lang/IllegalStateException", message);
        return 0;
    };

    PFN_vkGetInstanceProcAddr getProcAddr = getVulkanProcAddr(env);
    if (!getProcAddr) {
        delete session;
        return 0;
    }
    const auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(
        getProcAddr(VK_NULL_HANDLE, "vkCreateInstance"));
    if (!createInstance) return fail("Vulkan loader did not expose vkCreateInstance for the headless uploader.");

    VkApplicationInfo applicationInfo{};
    applicationInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    applicationInfo.pApplicationName = "Germano RTX Geometry Uploader";
    applicationInfo.applicationVersion = VK_MAKE_VERSION(0, 2, 0);
    applicationInfo.pEngineName = "Germano RTX";
    applicationInfo.engineVersion = VK_MAKE_VERSION(0, 2, 0);
    applicationInfo.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo instanceInfo{};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &applicationInfo;
    VkResult result = createInstance(&instanceInfo, nullptr, &session->instance);
    if (result != VK_SUCCESS || session->instance == VK_NULL_HANDLE) {
        return fail("Headless vkCreateInstance failed with VkResult " + std::to_string(result) + ".");
    }

    session->destroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(
        getProcAddr(session->instance, "vkDestroyInstance"));
    session->enumeratePhysicalDevices = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        getProcAddr(session->instance, "vkEnumeratePhysicalDevices"));
    session->getPhysicalDeviceProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        getProcAddr(session->instance, "vkGetPhysicalDeviceProperties"));
    session->getQueueFamilyProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
        getProcAddr(session->instance, "vkGetPhysicalDeviceQueueFamilyProperties"));
    session->getPhysicalDeviceMemoryProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
        getProcAddr(session->instance, "vkGetPhysicalDeviceMemoryProperties"));
    session->getPhysicalDeviceFormatProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
        getProcAddr(session->instance, "vkGetPhysicalDeviceFormatProperties"));
    session->createDevice = reinterpret_cast<PFN_vkCreateDevice>(
        getProcAddr(session->instance, "vkCreateDevice"));
    session->getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(session->instance, "vkGetDeviceProcAddr"));
    if (!session->destroyInstance || !session->enumeratePhysicalDevices
        || !session->getPhysicalDeviceProperties || !session->getQueueFamilyProperties
        || !session->getPhysicalDeviceMemoryProperties || !session->getPhysicalDeviceFormatProperties
        || !session->createDevice || !session->getDeviceProcAddr) {
        return fail("Vulkan loader did not expose all headless device-selection functions.");
    }

    std::uint32_t physicalCount = 0;
    result = session->enumeratePhysicalDevices(session->instance, &physicalCount, nullptr);
    if (result != VK_SUCCESS || physicalCount == 0 || physicalCount > 32) {
        return fail("Headless vkEnumeratePhysicalDevices failed or returned no devices (VkResult "
            + std::to_string(result) + ").");
    }
    std::vector<VkPhysicalDevice> physicalDevices(physicalCount);
    result = session->enumeratePhysicalDevices(session->instance, &physicalCount, physicalDevices.data());
    if (result != VK_SUCCESS) {
        return fail("Could not read the headless Vulkan physical-device list (VkResult "
            + std::to_string(result) + ").");
    }
    physicalDevices.resize(physicalCount);

    std::uint64_t bestScore = 0;
    std::uint32_t bestQueueFamily = std::numeric_limits<std::uint32_t>::max();
    for (VkPhysicalDevice physicalDevice : physicalDevices) {
        VkPhysicalDeviceProperties properties{};
        session->getPhysicalDeviceProperties(physicalDevice, &properties);
        std::uint32_t familyCount = 0;
        session->getQueueFamilyProperties(physicalDevice, &familyCount, nullptr);
        if (familyCount == 0 || familyCount > 128) continue;
        std::vector<VkQueueFamilyProperties> families(familyCount);
        session->getQueueFamilyProperties(physicalDevice, &familyCount, families.data());
        families.resize(familyCount);

        for (std::uint32_t family = 0; family < familyCount; ++family) {
            if (families[family].queueCount == 0
                || (families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) continue;
            std::uint64_t score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 10000ULL
                : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 5000ULL
                : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 3000ULL : 1000ULL;
            if (properties.vendorID == 0x10DE) score += 1000ULL;
            if ((families[family].queueFlags & VK_QUEUE_TRANSFER_BIT) != 0) score += 100ULL;
            if (score > bestScore) {
                bestScore = score;
                session->physicalDevice = physicalDevice;
                session->properties = properties;
                bestQueueFamily = family;
            }
        }
    }
    if (session->physicalDevice == VK_NULL_HANDLE
        || bestQueueFamily == std::numeric_limits<std::uint32_t>::max()) {
        return fail("No Vulkan physical device with a graphics-capable queue was found for geometry upload.");
    }
    session->queueFamily = bestQueueFamily;

    const float queuePriority = 1.0F;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = session->queueFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &queuePriority;

    VkPhysicalDeviceFeatures enabledFeatures{};
    VkDeviceCreateInfo deviceInfo{};
    deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.pEnabledFeatures = &enabledFeatures;
    result = session->createDevice(session->physicalDevice, &deviceInfo, nullptr, &session->device);
    if (result != VK_SUCCESS || session->device == VK_NULL_HANDLE) {
        return fail("Headless vkCreateDevice failed with VkResult " + std::to_string(result) + ".");
    }

    std::string functionError;
    if (!loadGpuDeviceFunctions(session, functionError)) return fail(functionError);
    session->getDeviceQueue(session->device, session->queueFamily, 0, &session->queue);
    if (session->queue == VK_NULL_HANDLE) return fail("Vulkan returned a null graphics queue for geometry upload.");
    session->getPhysicalDeviceMemoryProperties(session->physicalDevice, &session->memoryProperties);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    poolInfo.queueFamilyIndex = session->queueFamily;
    result = session->createCommandPool(session->device, &poolInfo, nullptr, &session->commandPool);
    if (result != VK_SUCCESS || session->commandPool == VK_NULL_HANDLE) {
        return fail("vkCreateCommandPool for geometry uploads failed with VkResult "
            + std::to_string(result) + ".");
    }

    return toJavaLong(session);
}

JNIEXPORT jstring JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDescribeGpuUploadSession(
    JNIEnv *env, jclass, jlong rawSession) {
    if (rawSession == 0) {
        throwJava(env, "java/lang/IllegalArgumentException", "The Vulkan upload session handle is zero.");
        return nullptr;
    }
    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    std::ostringstream description;
    description << session->properties.deviceName
        << " | vendor=0x" << std::hex << session->properties.vendorID
        << " | device=0x" << session->properties.deviceID
        << std::dec << " | Vulkan="
        << VK_VERSION_MAJOR(session->properties.apiVersion) << "."
        << VK_VERSION_MINOR(session->properties.apiVersion) << "."
        << VK_VERSION_PATCH(session->properties.apiVersion)
        << " | queueFamily=" << session->queueFamily;
    return env->NewStringUTF(description.str().c_str());
}

JNIEXPORT jlongArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeUploadGeometry(
    JNIEnv *env, jclass, jlong rawSession, jbyteArray rawVertices, jbyteArray rawIndices) {
    if (rawSession == 0 || rawVertices == nullptr || rawIndices == nullptr) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "A valid upload session and non-null vertex/index byte arrays are required.");
        return nullptr;
    }
    const jsize vertexLength = env->GetArrayLength(rawVertices);
    const jsize indexLength = env->GetArrayLength(rawIndices);
    constexpr jsize MAX_BYTES = 64 * 1024 * 1024;
    if (vertexLength <= 0 || indexLength <= 0
        || vertexLength > MAX_BYTES || indexLength > MAX_BYTES
        || static_cast<std::int64_t>(vertexLength) + indexLength > MAX_BYTES) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "The Vulkan geometry upload must contain 1..64 MiB of combined vertex and index data.");
        return nullptr;
    }

    std::vector<std::uint8_t> vertices(static_cast<std::size_t>(vertexLength));
    std::vector<std::uint8_t> indices(static_cast<std::size_t>(indexLength));
    env->GetByteArrayRegion(rawVertices, 0, vertexLength, reinterpret_cast<jbyte *>(vertices.data()));
    if (env->ExceptionCheck()) return nullptr;
    env->GetByteArrayRegion(rawIndices, 0, indexLength, reinterpret_cast<jbyte *>(indices.data()));
    if (env->ExceptionCheck()) return nullptr;

    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    VkBuffer newVertexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory newVertexMemory = VK_NULL_HANDLE;
    VkBuffer newIndexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory newIndexMemory = VK_NULL_HANDLE;
    std::string error;

    if (!createAndUploadDeviceBuffer(
            session, vertices.data(), static_cast<VkDeviceSize>(vertices.size()),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            newVertexBuffer, newVertexMemory, error)) {
        throwJava(env, "java/lang/IllegalStateException", error);
        return nullptr;
    }
    if (!createAndUploadDeviceBuffer(
            session, indices.data(), static_cast<VkDeviceSize>(indices.size()),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            newIndexBuffer, newIndexMemory, error)) {
        destroyGpuBuffer(session, newVertexBuffer, newVertexMemory);
        throwJava(env, "java/lang/IllegalStateException", error);
        return nullptr;
    }

    destroyGpuBuffer(session, session->vertexBuffer, session->vertexMemory);
    destroyGpuBuffer(session, session->indexBuffer, session->indexMemory);
    session->vertexBuffer = newVertexBuffer;
    session->vertexMemory = newVertexMemory;
    session->indexBuffer = newIndexBuffer;
    session->indexMemory = newIndexMemory;
    session->vertexBufferBytes = static_cast<VkDeviceSize>(vertexLength);
    session->indexBufferBytes = static_cast<VkDeviceSize>(indexLength);

    const jlong values[] = {
        toJavaLong(session->vertexBuffer),
        toJavaLong(session->indexBuffer),
        static_cast<jlong>(vertexLength),
        static_cast<jlong>(indexLength)
    };
    jlongArray output = env->NewLongArray(4);
    if (!output) return nullptr;
    env->SetLongArrayRegion(output, 0, 4, values);
    return env->ExceptionCheck() ? nullptr : output;
}


JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeCreateOffscreenGraphicsPipeline(
    JNIEnv *env, jclass, jlong rawSession, jbyteArray rawVertexShader, jbyteArray rawFragmentShader,
    jint width, jint height) {
    if (rawSession == 0 || rawVertexShader == nullptr || rawFragmentShader == nullptr
        || width <= 0 || height <= 0 || width > 2048 || height > 2048) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "A valid Vulkan session, two SPIR-V shaders and bounded positive dimensions are required.");
        return;
    }
    const jsize vertexLength = env->GetArrayLength(rawVertexShader);
    const jsize fragmentLength = env->GetArrayLength(rawFragmentShader);
    constexpr jsize MAX_SHADER_BYTES = 4 * 1024 * 1024;
    if (vertexLength < 20 || fragmentLength < 20
        || vertexLength > MAX_SHADER_BYTES || fragmentLength > MAX_SHADER_BYTES
        || (vertexLength % 4) != 0 || (fragmentLength % 4) != 0) {
        throwJava(env, "java/lang/IllegalArgumentException", "The offscreen shaders are not valid bounded SPIR-V byte streams.");
        return;
    }
    std::vector<std::uint32_t> vertexCode(static_cast<std::size_t>(vertexLength / 4));
    std::vector<std::uint32_t> fragmentCode(static_cast<std::size_t>(fragmentLength / 4));
    env->GetByteArrayRegion(rawVertexShader, 0, vertexLength, reinterpret_cast<jbyte *>(vertexCode.data()));
    if (env->ExceptionCheck()) return;
    env->GetByteArrayRegion(rawFragmentShader, 0, fragmentLength, reinterpret_cast<jbyte *>(fragmentCode.data()));
    if (env->ExceptionCheck()) return;
    if (vertexCode.front() != 0x07230203U || fragmentCode.front() != 0x07230203U) {
        throwJava(env, "java/lang/IllegalArgumentException", "A shader resource does not contain the SPIR-V magic word.");
        return;
    }

    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    std::string error;
    if (!initializeOffscreenGraphicsPipeline(
            session, vertexCode.data(), static_cast<std::size_t>(vertexLength),
            fragmentCode.data(), static_cast<std::size_t>(fragmentLength),
            static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), error)) {
        throwJava(env, "java/lang/IllegalStateException", error);
        return;
    }
}

JNIEXPORT jlongArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeRenderOffscreen(
    JNIEnv *env, jclass, jlong rawSession, jfloatArray rawViewProjection, jint indexCount) {
    if (rawSession == 0 || rawViewProjection == nullptr || indexCount <= 0) {
        throwJava(env, "java/lang/IllegalArgumentException",
                  "A valid session, camera matrix and positive index count are required for offscreen rendering.");
        return nullptr;
    }
    if (env->GetArrayLength(rawViewProjection) != 16) {
        throwJava(env, "java/lang/IllegalArgumentException", "The view-projection matrix must contain exactly 16 floats.");
        return nullptr;
    }
    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    if (session->graphicsPipeline == VK_NULL_HANDLE || session->framebuffer == VK_NULL_HANDLE
        || session->vertexBuffer == VK_NULL_HANDLE || session->indexBuffer == VK_NULL_HANDLE
        || session->readbackBuffer == VK_NULL_HANDLE) {
        throwJava(env, "java/lang/IllegalStateException", "The offscreen pipeline or uploaded scene buffers are not ready.");
        return nullptr;
    }
    if (static_cast<VkDeviceSize>(indexCount) * sizeof(std::uint32_t) > session->indexBufferBytes) {
        throwJava(env, "java/lang/IllegalArgumentException", "The requested draw exceeds the uploaded uint32 index buffer.");
        return nullptr;
    }

    float matrix[16]{};
    env->GetFloatArrayRegion(rawViewProjection, 0, 16, matrix);
    if (env->ExceptionCheck()) return nullptr;
    for (float value : matrix) {
        if (!std::isfinite(value)) {
            throwJava(env, "java/lang/IllegalArgumentException", "The view-projection matrix contains a non-finite value.");
            return nullptr;
        }
    }

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocation.commandPool = session->commandPool;
    allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocation.commandBufferCount = 1;
    VkResult result = session->allocateCommandBuffers(session->device, &allocation, &commandBuffer);
    if (result != VK_SUCCESS || commandBuffer == VK_NULL_HANDLE) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkAllocateCommandBuffers for offscreen drawing failed with VkResult " + std::to_string(result) + ".");
        return nullptr;
    }
    auto freeCommand = [&]() {
        if (commandBuffer != VK_NULL_HANDLE) {
            session->freeCommandBuffers(session->device, session->commandPool, 1, &commandBuffer);
            commandBuffer = VK_NULL_HANDLE;
        }
    };

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = session->beginCommandBuffer(commandBuffer, &begin);
    if (result != VK_SUCCESS) {
        freeCommand();
        throwJava(env, "java/lang/IllegalStateException",
                  "vkBeginCommandBuffer for offscreen drawing failed with VkResult " + std::to_string(result) + ".");
        return nullptr;
    }

    VkClearValue clearValues[2]{};
    clearValues[0].color = {{0.015f, 0.025f, 0.05f, 1.0f}};
    clearValues[1].depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo renderBegin{};
    renderBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderBegin.renderPass = session->renderPass;
    renderBegin.framebuffer = session->framebuffer;
    renderBegin.renderArea = {{0, 0}, {session->renderWidth, session->renderHeight}};
    renderBegin.clearValueCount = 2;
    renderBegin.pClearValues = clearValues;
    session->cmdBeginRenderPass(commandBuffer, &renderBegin, VK_SUBPASS_CONTENTS_INLINE);
    session->cmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, session->graphicsPipeline);
    const VkDeviceSize vertexOffset = 0;
    session->cmdBindVertexBuffers(commandBuffer, 0, 1, &session->vertexBuffer, &vertexOffset);
    session->cmdBindIndexBuffer(commandBuffer, session->indexBuffer, 0, VK_INDEX_TYPE_UINT32);
    session->cmdPushConstants(
        commandBuffer, session->pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(matrix), matrix);
    session->cmdDrawIndexed(commandBuffer, static_cast<std::uint32_t>(indexCount), 1, 0, 0, 0);
    session->cmdEndRenderPass(commandBuffer);

    VkBufferImageCopy copy{};
    copy.bufferOffset = 0;
    copy.bufferRowLength = 0;
    copy.bufferImageHeight = 0;
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.mipLevel = 0;
    copy.imageSubresource.baseArrayLayer = 0;
    copy.imageSubresource.layerCount = 1;
    copy.imageOffset = {0, 0, 0};
    copy.imageExtent = {session->renderWidth, session->renderHeight, 1};
    session->cmdCopyImageToBuffer(
        commandBuffer, session->colorImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        session->readbackBuffer, 1, &copy);

    VkBufferMemoryBarrier hostBarrier{};
    hostBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    hostBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    hostBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    hostBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hostBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hostBarrier.buffer = session->readbackBuffer;
    hostBarrier.offset = 0;
    hostBarrier.size = VK_WHOLE_SIZE;
    session->cmdPipelineBarrier(
        commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
        0, 0, nullptr, 1, &hostBarrier, 0, nullptr);

    result = session->endCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        freeCommand();
        throwJava(env, "java/lang/IllegalStateException",
                  "vkEndCommandBuffer for offscreen drawing failed with VkResult " + std::to_string(result) + ".");
        return nullptr;
    }
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commandBuffer;
    result = session->queueSubmit(session->queue, 1, &submit, VK_NULL_HANDLE);
    if (result == VK_SUCCESS) result = session->queueWaitIdle(session->queue);
    freeCommand();
    if (result != VK_SUCCESS) {
        throwJava(env, "java/lang/IllegalStateException",
                  "Vulkan queue submission for offscreen drawing failed with VkResult " + std::to_string(result) + ".");
        return nullptr;
    }

    void *mapped = nullptr;
    result = session->mapMemory(session->device, session->readbackMemory, 0, VK_WHOLE_SIZE, 0, &mapped);
    if (result != VK_SUCCESS || mapped == nullptr) {
        throwJava(env, "java/lang/IllegalStateException",
                  "vkMapMemory for offscreen pixel readback failed with VkResult " + std::to_string(result) + ".");
        return nullptr;
    }
    if ((session->readbackMemoryFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0) {
        VkMappedMemoryRange invalidate{};
        invalidate.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        invalidate.memory = session->readbackMemory;
        invalidate.offset = 0;
        invalidate.size = VK_WHOLE_SIZE;
        result = session->invalidateMappedMemoryRanges(session->device, 1, &invalidate);
        if (result != VK_SUCCESS) {
            session->unmapMemory(session->device, session->readbackMemory);
            throwJava(env, "java/lang/IllegalStateException",
                      "vkInvalidateMappedMemoryRanges for offscreen readback failed with VkResult "
                          + std::to_string(result) + ".");
            return nullptr;
        }
    }

    const auto *pixels = static_cast<const std::uint8_t *>(mapped);
    const std::size_t pixelCount = static_cast<std::size_t>(session->renderWidth) * session->renderHeight;
    std::uint64_t coveredPixels = 0;
    std::uint64_t hash = 1469598103934665603ULL;
    for (std::size_t pixel = 0; pixel < pixelCount; ++pixel) {
        const std::size_t offset = pixel * 4;
        const int difference = std::abs(static_cast<int>(pixels[offset]) - 4)
            + std::abs(static_cast<int>(pixels[offset + 1]) - 6)
            + std::abs(static_cast<int>(pixels[offset + 2]) - 13);
        if (difference > 5) ++coveredPixels;
        for (std::size_t channel = 0; channel < 4; ++channel) {
            hash ^= pixels[offset + channel];
            hash *= 1099511628211ULL;
        }
    }
    session->unmapMemory(session->device, session->readbackMemory);

    const jlong values[] = {
        static_cast<jlong>(session->renderWidth),
        static_cast<jlong>(session->renderHeight),
        static_cast<jlong>(coveredPixels),
        static_cast<jlong>(hash),
        static_cast<jlong>(indexCount)
    };
    jlongArray output = env->NewLongArray(5);
    if (!output) return nullptr;
    env->SetLongArrayRegion(output, 0, 5, values);
    return env->ExceptionCheck() ? nullptr : output;
}

JNIEXPORT jbyteArray JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeReadOffscreenPixels(
    JNIEnv *env, jclass, jlong rawSession) {
    if (rawSession == 0) {
        throwJava(env, "java/lang/IllegalArgumentException", "A valid Vulkan session is required for pixel readback.");
        return nullptr;
    }
    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    if (!session || session->device == VK_NULL_HANDLE
        || session->readbackBuffer == VK_NULL_HANDLE
        || session->readbackMemory == VK_NULL_HANDLE
        || session->renderWidth == 0 || session->renderHeight == 0) {
        throwJava(env, "java/lang/IllegalStateException", "The offscreen color readback target is not ready.");
        return nullptr;
    }

    const VkDeviceSize byteCount =
        static_cast<VkDeviceSize>(session->renderWidth) * session->renderHeight * 4;
    if (byteCount == 0 || byteCount > session->readbackAllocationSize
        || byteCount > static_cast<VkDeviceSize>(std::numeric_limits<jsize>::max())) {
        throwJava(env, "java/lang/IllegalStateException", "The offscreen pixel readback size is invalid.");
        return nullptr;
    }

    void *mapped = nullptr;
    VkResult result = session->mapMemory(
        session->device, session->readbackMemory, 0, VK_WHOLE_SIZE, 0, &mapped);
    if (result != VK_SUCCESS || mapped == nullptr) {
        throwJava(env, "java/lang/IllegalStateException",
            "vkMapMemory for the offscreen preview failed with VkResult " + std::to_string(result) + ".");
        return nullptr;
    }

    if ((session->readbackMemoryFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0) {
        VkMappedMemoryRange invalidate{};
        invalidate.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        invalidate.memory = session->readbackMemory;
        invalidate.offset = 0;
        invalidate.size = VK_WHOLE_SIZE;
        result = session->invalidateMappedMemoryRanges(session->device, 1, &invalidate);
        if (result != VK_SUCCESS) {
            session->unmapMemory(session->device, session->readbackMemory);
            throwJava(env, "java/lang/IllegalStateException",
                "vkInvalidateMappedMemoryRanges for the offscreen preview failed with VkResult "
                    + std::to_string(result) + ".");
            return nullptr;
        }
    }

    jbyteArray output = env->NewByteArray(static_cast<jsize>(byteCount));
    if (output) {
        env->SetByteArrayRegion(
            output, 0, static_cast<jsize>(byteCount), static_cast<const jbyte *>(mapped));
    }
    session->unmapMemory(session->device, session->readbackMemory);
    return env->ExceptionCheck() ? nullptr : output;
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeClearUploadedGeometry(
    JNIEnv *env, jclass, jlong rawSession) {
    if (rawSession == 0) {
        throwJava(env, "java/lang/IllegalArgumentException", "A valid Vulkan upload session is required to clear geometry.");
        return;
    }

    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    if (!session || session->device == VK_NULL_HANDLE) {
        throwJava(env, "java/lang/IllegalStateException", "The Vulkan upload session is not ready to clear geometry.");
        return;
    }

    if (session->deviceWaitIdle) {
        const VkResult waitResult = session->deviceWaitIdle(session->device);
        if (waitResult != VK_SUCCESS) {
            throwJava(env, "java/lang/IllegalStateException",
                "vkDeviceWaitIdle before clearing geometry failed with VkResult " + std::to_string(waitResult) + ".");
            return;
        }
    }

    destroyGpuBuffer(session, session->vertexBuffer, session->vertexMemory);
    destroyGpuBuffer(session, session->indexBuffer, session->indexMemory);
    session->vertexBuffer = VK_NULL_HANDLE;
    session->vertexMemory = VK_NULL_HANDLE;
    session->indexBuffer = VK_NULL_HANDLE;
    session->indexMemory = VK_NULL_HANDLE;
    session->vertexBufferBytes = 0;
    session->indexBufferBytes = 0;
}

JNIEXPORT void JNICALL
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyGpuUploadSession(
    JNIEnv *, jclass, jlong rawSession) {
    if (rawSession == 0) return;
    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    releaseGpuUploadSession(session);
}

} // extern "C"
