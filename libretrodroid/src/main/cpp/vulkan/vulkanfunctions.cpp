/*
 *     Copyright (C) 2026  neolao
 *
 *     This program is free software: you can redistribute it and/or modify
 *     it under the terms of the GNU General Public License as published by
 *     the Free Software Foundation, either version 3 of the License, or
 *     (at your option) any later version.
 *
 *     This program is distributed in the hope that it will be useful,
 *     but WITHOUT ANY WARRANTY; without even the implied warranty of
 *     MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *     GNU General Public License for more details.
 *
 *     You should have received a copy of the GNU General Public License
 *     along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "vulkanfunctions.h"

#include <dlfcn.h>
#include <cstring>

#include "../log.h"

namespace libretrodroid {

bool VulkanFunctions::loadLibrary() {
    void* library = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!library) return false;

    vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr"));
    if (!vkGetInstanceProcAddr) return false;

#define LIBRETRODROID_LOAD(name) \
    name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(VK_NULL_HANDLE, #name)); \
    if (!name) return false;
    LIBRETRODROID_VK_GLOBAL_FUNCTIONS(LIBRETRODROID_LOAD)
#undef LIBRETRODROID_LOAD
    return true;
}

bool VulkanFunctions::loadInstance(VkInstance instance) {
#define LIBRETRODROID_LOAD(name) \
    name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name)); \
    if (!name) return false;
    LIBRETRODROID_VK_INSTANCE_FUNCTIONS(LIBRETRODROID_LOAD)
#undef LIBRETRODROID_LOAD
    return true;
}

bool VulkanFunctions::loadDevice(VkDevice device) {
#define LIBRETRODROID_LOAD(name) \
    name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name)); \
    if (!name) return false;
    LIBRETRODROID_VK_DEVICE_FUNCTIONS(LIBRETRODROID_LOAD)
#undef LIBRETRODROID_LOAD
    vkGetSemaphoreFdKHR =
        reinterpret_cast<PFN_vkGetSemaphoreFdKHR>(vkGetDeviceProcAddr(device, "vkGetSemaphoreFdKHR"));
    return true;
}

template<typename Function>
static bool loadSymbol(void* library, const char* name, Function& function) {
    function = reinterpret_cast<Function>(dlsym(library, name));
    if (!function) LOGI("Vulkan: %s is missing", name);
    return function != nullptr;
}

template<typename Function>
static bool loadEglSymbol(const char* name, Function& function) {
    function = reinterpret_cast<Function>(eglGetProcAddress(name));
    if (!function) LOGI("Vulkan: %s is missing", name);
    return function != nullptr;
}

bool AndroidGraphicsFunctions::load() {
    void* window = dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
    void* media = dlopen("libmediandk.so", RTLD_NOW | RTLD_LOCAL);
    if (!window || !media) return false;

    return loadSymbol(window, "AHardwareBuffer_allocate", allocateBuffer) &&
        loadSymbol(window, "AHardwareBuffer_release", releaseBuffer) &&
        loadSymbol(media, "AImageReader_newWithUsage", newImageReader) &&
        loadSymbol(media, "AImageReader_delete", deleteImageReader) &&
        loadSymbol(media, "AImageReader_getWindow", getWindow);
}

/** Whole-word search: one extension name can start another one. */
static bool hasExtension(const char* extensions, const char* name) {
    if (!extensions) return false;
    size_t length = strlen(name);
    for (const char* found = strstr(extensions, name); found; found = strstr(found + length, name)) {
        bool starts = found == extensions || found[-1] == ' ';
        bool ends = found[length] == ' ' || found[length] == '\0';
        if (starts && ends) return true;
    }
    return false;
}

bool EglSharingFunctions::load() {
    const char* extensions = eglQueryString(eglGetCurrentDisplay(), EGL_EXTENSIONS);
    if (!hasExtension(extensions, "EGL_ANDROID_image_native_buffer")) {
        LOGI("Vulkan: OpenGL ES cannot use a shared image");
        return false;
    }
    canWaitForFence = hasExtension(extensions, "EGL_ANDROID_native_fence_sync") &&
        hasExtension(extensions, "EGL_KHR_wait_sync") &&
        loadEglSymbol("eglCreateSyncKHR", createSync) &&
        loadEglSymbol("eglDestroySyncKHR", destroySync) &&
        loadEglSymbol("eglWaitSyncKHR", waitSync);
    return loadEglSymbol("eglGetNativeClientBufferANDROID", getNativeClientBuffer) &&
        loadEglSymbol("eglCreateImageKHR", createImage) &&
        loadEglSymbol("eglDestroyImageKHR", destroyImage) &&
        loadEglSymbol("glEGLImageTargetTexture2DOES", targetTexture);
}

} //namespace libretrodroid
