#include <jni.h>
#include <vulkan/vulkan.h>

#include <cstdint>
#include <mutex>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  define SDL3_CALL __cdecl
#else
#  include <dlfcn.h>
#  define SDL3_CALL
#endif

struct SDL_Window; // Opaque SDL3 window owned by Minecraft.

namespace {
constexpr std::uint64_t SDL_WINDOW_VULKAN_FLAG = 0x0000000010000000ULL;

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

} // extern "C"
