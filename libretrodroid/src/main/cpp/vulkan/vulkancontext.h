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

#ifndef LIBRETRODROID_VULKANCONTEXT_H
#define LIBRETRODROID_VULKANCONTEXT_H

#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_ANDROID_KHR

#include <array>
#include <memory>
#include <mutex>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include "../../libretro-common/include/libretro.h"
#include "../../libretro-common/include/libretro_vulkan.h"
#include "vulkanfunctions.h"

namespace libretrodroid {

/**
 * The Vulkan side of a core that renders with Vulkan, while the app keeps drawing with OpenGL ES: each frame of the core is copied
 * to an AHardwareBuffer, which is also a GL texture. Every call is made on the thread of the GL context.
 */
class VulkanContext {
public:
    /** Null when this device cannot do it: no Vulkan 1.1, or no way to share an image with OpenGL ES. */
    static std::unique_ptr<VulkanContext> create();

    ~VulkanContext();
    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    /** Lets the core create its device; to call once, with a current GL context, before its context_reset. */
    bool createDevice(const retro_hw_render_context_negotiation_interface_vulkan& negotiation);

    const retro_hw_render_interface* getInterface() const;

    /** Copies the image the core gave to a GL texture of the same size, which [getTexture] returns from then on. */
    void presentFrame(unsigned width, unsigned height);

    /** Whether Vulkan stopped working: nothing is presented any more. Never thrown, as the core is what calls. */
    bool hasFailed() const;

    /** The last frame, 0 before the first one. */
    GLuint getTexture() const;

private:
    /** The frames in flight: the core draws one while the GPU still works on the others. */
    static constexpr unsigned SLOT_COUNT = 3;

    struct Slot {
        VkFence copied = VK_NULL_HANDLE;
        VkSemaphore readable = VK_NULL_HANDLE;
        VkCommandBuffer commands = VK_NULL_HANDLE;
        AHardwareBuffer* buffer = nullptr;
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        EGLImageKHR eglImage = EGL_NO_IMAGE_KHR;
        GLuint texture = 0;
        /** Set once GL has moved on to another slot: signalled when it has finished reading this one. */
        GLsync released = nullptr;
    };

    VulkanContext() = default;

    bool createInstance();
    bool createSurface();
    bool pickGpu();
    bool createSlots();
    std::vector<const char*> extensionsForUs() const;
    bool askCoreForDevice(
        const retro_hw_render_context_negotiation_interface_vulkan& negotiation,
        retro_vulkan_context& context
    );
    void resizeSlots(unsigned width, unsigned height);
    void createBuffer(Slot& slot);
    void destroyBuffer(Slot& slot);
    void copyToSlot(Slot& slot);
    void waitForCopyInGl(Slot& slot);
    void waitForCopy(Slot& slot);
    void waitForGlToFinishReading(Slot& slot);
    void fail(const char* reason);
    uint32_t memoryTypeOf(uint32_t allowedTypes) const;

    static VkDevice createDeviceForCore(VkPhysicalDevice gpu, void* opaque, const VkDeviceCreateInfo* info);
    static void setImage(void* handle, const retro_vulkan_image* image, uint32_t, const VkSemaphore*, uint32_t);
    static uint32_t getSyncIndex(void* handle);
    static uint32_t getSyncIndexMask(void* handle);
    static void waitSyncIndex(void* handle);
    static void setCommandBuffers(void*, uint32_t, const VkCommandBuffer*);
    static void lockQueue(void* handle);
    static void unlockQueue(void* handle);
    static void setSignalSemaphore(void*, VkSemaphore);

    VulkanFunctions vk;
    AndroidGraphicsFunctions android;
    EglSharingFunctions egl;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    AImageReader* surfaceImageReader = nullptr;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    bool gpuWaitsForCopy = false;
    std::mutex queueLock;
    VkCommandPool commandPool = VK_NULL_HANDLE;

    retro_hw_render_interface_vulkan coreInterface = {};
    const retro_vulkan_image* coreImage = nullptr;

    std::array<Slot, SLOT_COUNT> slots;
    unsigned currentSlot = 0;
    int shownSlot = -1;
    unsigned bufferWidth = 0;
    unsigned bufferHeight = 0;
    bool failed = false;
};

} //namespace libretrodroid

#endif //LIBRETRODROID_VULKANCONTEXT_H
