#include <jni.h>
#include "dev_vicgermano_germanort_nativebridge_NativeRendererBridge.h"
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdint>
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

    PFN_vkDestroyInstance destroyInstance = nullptr;
    PFN_vkEnumeratePhysicalDevices enumeratePhysicalDevices = nullptr;
    PFN_vkGetPhysicalDeviceProperties getPhysicalDeviceProperties = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties getQueueFamilyProperties = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties getPhysicalDeviceMemoryProperties = nullptr;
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
};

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
    session->createDevice = reinterpret_cast<PFN_vkCreateDevice>(
        getProcAddr(session->instance, "vkCreateDevice"));
    session->getDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        getProcAddr(session->instance, "vkGetDeviceProcAddr"));
    if (!session->destroyInstance || !session->enumeratePhysicalDevices
        || !session->getPhysicalDeviceProperties || !session->getQueueFamilyProperties
        || !session->getPhysicalDeviceMemoryProperties || !session->createDevice
        || !session->getDeviceProcAddr) {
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
Java_dev_vicgermano_germanort_nativebridge_NativeRendererBridge_nativeDestroyGpuUploadSession(
    JNIEnv *, jclass, jlong rawSession) {
    if (rawSession == 0) return;
    auto *session = fromJavaLong<GpuUploadSession *>(rawSession);
    releaseGpuUploadSession(session);
}

} // extern "C"
