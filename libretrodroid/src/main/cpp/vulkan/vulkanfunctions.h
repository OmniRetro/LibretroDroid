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

#ifndef LIBRETRODROID_VULKANFUNCTIONS_H
#define LIBRETRODROID_VULKANFUNCTIONS_H

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR
#endif

#include <vulkan/vulkan.h>
#include <android/hardware_buffer.h>
#include <android/native_window.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

struct AImageReader;

namespace libretrodroid {

#define LIBRETRODROID_VK_GLOBAL_FUNCTIONS(X) \
    X(vkCreateInstance) \
    X(vkEnumerateInstanceVersion)

#define LIBRETRODROID_VK_INSTANCE_FUNCTIONS(X) \
    X(vkDestroyInstance) \
    X(vkEnumeratePhysicalDevices) \
    X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkEnumerateDeviceExtensionProperties) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkCreateAndroidSurfaceKHR) \
    X(vkDestroySurfaceKHR) \
    X(vkCreateDevice) \
    X(vkGetDeviceProcAddr)

#define LIBRETRODROID_VK_DEVICE_FUNCTIONS(X) \
    X(vkDestroyDevice) \
    X(vkDeviceWaitIdle) \
    X(vkQueueSubmit) \
    X(vkCreateFence) \
    X(vkDestroyFence) \
    X(vkWaitForFences) \
    X(vkResetFences) \
    X(vkCreateSemaphore) \
    X(vkDestroySemaphore) \
    X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) \
    X(vkAllocateCommandBuffers) \
    X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) \
    X(vkCmdPipelineBarrier) \
    X(vkCmdBlitImage) \
    X(vkCreateImage) \
    X(vkDestroyImage) \
    X(vkAllocateMemory) \
    X(vkFreeMemory) \
    X(vkBindImageMemory) \
    X(vkGetAndroidHardwareBufferPropertiesANDROID)

/** Loaded at runtime: the app also runs on Android versions without Vulkan. */
struct VulkanFunctions {
#define LIBRETRODROID_DECLARE(name) PFN_##name name = nullptr;
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
    LIBRETRODROID_VK_GLOBAL_FUNCTIONS(LIBRETRODROID_DECLARE)
    LIBRETRODROID_VK_INSTANCE_FUNCTIONS(LIBRETRODROID_DECLARE)
    LIBRETRODROID_VK_DEVICE_FUNCTIONS(LIBRETRODROID_DECLARE)
    /** Null when the device lacks the extension. */
    LIBRETRODROID_DECLARE(vkGetSemaphoreFdKHR)
#undef LIBRETRODROID_DECLARE

    bool loadLibrary();
    bool loadInstance(VkInstance instance);
    bool loadDevice(VkDevice device);
};

/** Functions of Android 8 and later, absent from the older versions the app supports. */
struct AndroidGraphicsFunctions {
    int (*allocateBuffer)(const AHardwareBuffer_Desc*, AHardwareBuffer**) = nullptr;
    void (*releaseBuffer)(AHardwareBuffer*) = nullptr;
    int32_t (*newImageReader)(int32_t, int32_t, int32_t, uint64_t, int32_t, AImageReader**) = nullptr;
    void (*deleteImageReader)(AImageReader*) = nullptr;
    int32_t (*getWindow)(AImageReader*, ANativeWindow**) = nullptr;

    bool load();
};

struct EglSharingFunctions {
    PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC getNativeClientBuffer = nullptr;
    PFNEGLCREATEIMAGEKHRPROC createImage = nullptr;
    PFNEGLDESTROYIMAGEKHRPROC destroyImage = nullptr;
    PFNGLEGLIMAGETARGETTEXTURE2DOESPROC targetTexture = nullptr;

    /** Only when [canWaitForFence]. */
    PFNEGLCREATESYNCKHRPROC createSync = nullptr;
    PFNEGLDESTROYSYNCKHRPROC destroySync = nullptr;
    PFNEGLWAITSYNCKHRPROC waitSync = nullptr;
    bool canWaitForFence = false;

    bool load();
};

} //namespace libretrodroid

#endif //LIBRETRODROID_VULKANFUNCTIONS_H
