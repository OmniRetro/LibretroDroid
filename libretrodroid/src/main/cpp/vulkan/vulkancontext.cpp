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

#include "vulkancontext.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unistd.h>

#include "../log.h"

namespace libretrodroid {

/** What sharing an image with OpenGL ES takes, and the swapchain extension the cores ask for. */
static const std::vector<const char*> DEVICE_EXTENSIONS = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME,
    VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME,
};

static constexpr int32_t SURFACE_SIZE = 16;
static constexpr int32_t SURFACE_IMAGES = 2;
/** Far more than a frame takes: past it, the GPU no longer answers. */
static constexpr uint64_t WAIT_TIMEOUT_NS = 5000000000;

static void check(VkResult result, const char* action) {
    if (result != VK_SUCCESS) {
        LOGE("Vulkan: cannot %s (%d)", action, result);
        throw std::runtime_error(std::string("Vulkan: cannot ") + action);
    }
}

std::unique_ptr<VulkanContext> VulkanContext::create() {
    std::unique_ptr<VulkanContext> context(new VulkanContext());
    if (!context->vk.loadLibrary() || !context->android.load() || !context->egl.load()) {
        LOGI("Vulkan: this device has not all the functions needed");
        return nullptr;
    }
    if (!context->createInstance() || !context->createSurface() || !context->pickGpu()) {
        return nullptr;
    }
    return context;
}

VulkanContext::~VulkanContext() {
    if (device) {
        vk.vkDeviceWaitIdle(device);
        for (auto& slot : slots) {
            destroyBuffer(slot);
            if (slot.copied) vk.vkDestroyFence(device, slot.copied, nullptr);
            if (slot.readable) vk.vkDestroySemaphore(device, slot.readable, nullptr);
        }
        if (commandPool) vk.vkDestroyCommandPool(device, commandPool, nullptr);
        vk.vkDestroyDevice(device, nullptr);
    }
    if (surface) vk.vkDestroySurfaceKHR(instance, surface, nullptr);
    if (surfaceImageReader) android.deleteImageReader(surfaceImageReader);
    if (instance && vk.vkDestroyInstance) vk.vkDestroyInstance(instance, nullptr);
}

bool VulkanContext::createInstance() {
    uint32_t version = 0;
    if (vk.vkEnumerateInstanceVersion(&version) != VK_SUCCESS || version < VK_API_VERSION_1_1) {
        LOGI("Vulkan: version 1.1 is needed");
        return false;
    }

    VkApplicationInfo application { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    application.apiVersion = VK_API_VERSION_1_1;

    std::vector<const char*> extensions = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
    };
    VkInstanceCreateInfo info { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    info.pApplicationInfo = &application;
    info.enabledExtensionCount = extensions.size();
    info.ppEnabledExtensionNames = extensions.data();
    if (vk.vkCreateInstance(&info, nullptr, &instance) != VK_SUCCESS) {
        LOGE("Vulkan: cannot create the instance");
        return false;
    }
    return vk.loadInstance(instance);
}

/** A window nothing is ever drawn to: a core only creates its images when it is given a surface. */
bool VulkanContext::createSurface() {
    auto usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT;
    auto format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    if (android.newImageReader(SURFACE_SIZE, SURFACE_SIZE, format, usage, SURFACE_IMAGES, &surfaceImageReader) != 0) {
        LOGE("Vulkan: cannot create the window of the surface");
        surfaceImageReader = nullptr;
        return false;
    }
    VkAndroidSurfaceCreateInfoKHR info { VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR };
    if (android.getWindow(surfaceImageReader, &info.window) != 0) {
        return false;
    }
    return vk.vkCreateAndroidSurfaceKHR(instance, &info, nullptr, &surface) == VK_SUCCESS;
}

bool VulkanContext::pickGpu() {
    uint32_t count = 0;
    vk.vkEnumeratePhysicalDevices(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> candidates(count);
    vk.vkEnumeratePhysicalDevices(instance, &count, candidates.data());

    for (auto candidate : candidates) {
        VkPhysicalDeviceProperties properties;
        vk.vkGetPhysicalDeviceProperties(candidate, &properties);

        uint32_t extensionCount = 0;
        vk.vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> extensions(extensionCount);
        vk.vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extensionCount, extensions.data());

        auto isMissing = [&](const char* name) {
            return std::none_of(extensions.begin(), extensions.end(), [&](const auto& extension) {
                return strcmp(extension.extensionName, name) == 0;
            });
        };
        auto missing = std::find_if(DEVICE_EXTENSIONS.begin(), DEVICE_EXTENSIONS.end(), isMissing);
        if (properties.apiVersion < VK_API_VERSION_1_1 || missing != DEVICE_EXTENSIONS.end()) {
            const char* reason = "Vulkan 1.1";
            if (missing != DEVICE_EXTENSIONS.end()) {
                reason = *missing;
            }
            LOGI("Vulkan: %s has not %s", properties.deviceName, reason);
            continue;
        }
        LOGI("Vulkan: using %s", properties.deviceName);
        gpu = candidate;
        gpuWaitsForCopy = egl.canWaitForFence && !isMissing(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME);
        return true;
    }
    return false;
}


VkDevice VulkanContext::createDeviceForCore(VkPhysicalDevice gpu, void* opaque, const VkDeviceCreateInfo* info) {
    auto* self = static_cast<VulkanContext*>(opaque);

    std::vector<const char*> extensions(
        info->ppEnabledExtensionNames,
        info->ppEnabledExtensionNames + info->enabledExtensionCount
    );
    for (auto name : self->extensionsForUs()) {
        auto same = [&](const char* enabled) { return strcmp(enabled, name) == 0; };
        if (std::none_of(extensions.begin(), extensions.end(), same)) {
            extensions.push_back(name);
        }
    }

    VkDeviceCreateInfo completed = *info;
    completed.enabledExtensionCount = extensions.size();
    completed.ppEnabledExtensionNames = extensions.data();

    VkDevice created = VK_NULL_HANDLE;
    VkResult result = self->vk.vkCreateDevice(gpu, &completed, nullptr, &created);
    if (result != VK_SUCCESS) {
        LOGE("Vulkan: cannot create the device (%d)", result);
        return VK_NULL_HANDLE;
    }
    return created;
}

/** The extensions a device needs for us, besides the ones the core wants. */
std::vector<const char*> VulkanContext::extensionsForUs() const {
    std::vector<const char*> extensions = DEVICE_EXTENSIONS;
    if (gpuWaitsForCopy) {
        extensions.push_back(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME);
    }
    return extensions;
}

bool VulkanContext::askCoreForDevice(
    const retro_hw_render_context_negotiation_interface_vulkan& negotiation,
    retro_vulkan_context& context
) {
    if (negotiation.interface_version >= 2 && negotiation.create_device2) {
        return negotiation.create_device2(
            &context, instance, gpu, surface, vk.vkGetInstanceProcAddr, &VulkanContext::createDeviceForCore, this
        );
    }
    if (!negotiation.create_device) {
        return false;
    }
    // The older way: the core creates the device alone, and adds what we name to what it wants.
    auto extensions = extensionsForUs();
    VkPhysicalDeviceFeatures features = {};
    return negotiation.create_device(
        &context, instance, gpu, surface, vk.vkGetInstanceProcAddr,
        extensions.data(), extensions.size(), nullptr, 0, &features
    );
}

bool VulkanContext::createDevice(const retro_hw_render_context_negotiation_interface_vulkan& negotiation) {
    retro_vulkan_context context = {};
    if (!askCoreForDevice(negotiation, context)) {
        LOGE("Vulkan: the core could not create its device");
        return false;
    }

    gpu = context.gpu;
    device = context.device;
    queue = context.queue;
    queueFamily = context.queue_family_index;
    if (!vk.loadDevice(device)) {
        return false;
    }
    gpuWaitsForCopy = gpuWaitsForCopy && vk.vkGetSemaphoreFdKHR != nullptr;
    LOGI("Vulkan: the GPU waits for each copy by itself: %d", gpuWaitsForCopy);
    if (!createSlots()) {
        return false;
    }

    coreInterface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
    coreInterface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
    coreInterface.handle = this;
    coreInterface.instance = instance;
    coreInterface.gpu = gpu;
    coreInterface.device = device;
    coreInterface.get_device_proc_addr = vk.vkGetDeviceProcAddr;
    coreInterface.get_instance_proc_addr = vk.vkGetInstanceProcAddr;
    coreInterface.queue = queue;
    coreInterface.queue_index = queueFamily;
    coreInterface.set_image = &VulkanContext::setImage;
    coreInterface.get_sync_index = &VulkanContext::getSyncIndex;
    coreInterface.get_sync_index_mask = &VulkanContext::getSyncIndexMask;
    coreInterface.set_command_buffers = &VulkanContext::setCommandBuffers;
    coreInterface.wait_sync_index = &VulkanContext::waitSyncIndex;
    coreInterface.lock_queue = &VulkanContext::lockQueue;
    coreInterface.unlock_queue = &VulkanContext::unlockQueue;
    coreInterface.set_signal_semaphore = &VulkanContext::setSignalSemaphore;
    return true;
}

const retro_hw_render_interface* VulkanContext::getInterface() const {
    if (!coreInterface.handle) return nullptr;
    return reinterpret_cast<const retro_hw_render_interface*>(&coreInterface);
}

bool VulkanContext::createSlots() {
    VkCommandPoolCreateInfo poolInfo { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamily;
    if (vk.vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) return false;

    for (auto& slot : slots) {
        // Signalled: the core waits for a slot before its first use.
        VkFenceCreateInfo fenceInfo { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        if (vk.vkCreateFence(device, &fenceInfo, nullptr, &slot.copied) != VK_SUCCESS) return false;

        if (gpuWaitsForCopy) {
            VkExportSemaphoreCreateInfo exportInfo { VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO };
            exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
            VkSemaphoreCreateInfo semaphoreInfo { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
            semaphoreInfo.pNext = &exportInfo;
            if (vk.vkCreateSemaphore(device, &semaphoreInfo, nullptr, &slot.readable) != VK_SUCCESS) return false;
        }

        VkCommandBufferAllocateInfo commandsInfo { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        commandsInfo.commandPool = commandPool;
        commandsInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        commandsInfo.commandBufferCount = 1;
        if (vk.vkAllocateCommandBuffers(device, &commandsInfo, &slot.commands) != VK_SUCCESS) return false;
    }
    return true;
}

uint32_t VulkanContext::memoryTypeOf(uint32_t allowedTypes) const {
    VkPhysicalDeviceMemoryProperties properties;
    vk.vkGetPhysicalDeviceMemoryProperties(gpu, &properties);
    for (uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        if (allowedTypes & (1u << i)) return i;
    }
    throw std::runtime_error("Vulkan: no memory for a shared image");
}

void VulkanContext::createBuffer(Slot& slot) {
    AHardwareBuffer_Desc description = {};
    description.width = bufferWidth;
    description.height = bufferHeight;
    description.layers = 1;
    description.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    description.usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT;
    if (android.allocateBuffer(&description, &slot.buffer) != 0) {
        slot.buffer = nullptr;
        throw std::runtime_error("Vulkan: cannot allocate a shared image");
    }

    VkExternalMemoryImageCreateInfo externalInfo { VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO };
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
    VkImageCreateInfo imageInfo { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    imageInfo.pNext = &externalInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageInfo.extent = { bufferWidth, bufferHeight, 1 };
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    check(vk.vkCreateImage(device, &imageInfo, nullptr, &slot.image), "create a shared image");

    VkAndroidHardwareBufferPropertiesANDROID properties {
        VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID
    };
    check(vk.vkGetAndroidHardwareBufferPropertiesANDROID(device, slot.buffer, &properties), "read a shared image");

    VkImportAndroidHardwareBufferInfoANDROID importInfo {
        VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID
    };
    importInfo.buffer = slot.buffer;
    VkMemoryDedicatedAllocateInfo dedicatedInfo { VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO };
    dedicatedInfo.pNext = &importInfo;
    dedicatedInfo.image = slot.image;
    VkMemoryAllocateInfo memoryInfo { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    memoryInfo.pNext = &dedicatedInfo;
    memoryInfo.allocationSize = properties.allocationSize;
    memoryInfo.memoryTypeIndex = memoryTypeOf(properties.memoryTypeBits);
    check(vk.vkAllocateMemory(device, &memoryInfo, nullptr, &slot.memory), "import a shared image");
    check(vk.vkBindImageMemory(device, slot.image, slot.memory, 0), "bind a shared image");

    const EGLint attributes[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE };
    slot.eglImage = egl.createImage(
        eglGetCurrentDisplay(),
        EGL_NO_CONTEXT,
        EGL_NATIVE_BUFFER_ANDROID,
        egl.getNativeClientBuffer(slot.buffer),
        attributes
    );
    if (slot.eglImage == EGL_NO_IMAGE_KHR) {
        throw std::runtime_error("Vulkan: cannot give a shared image to OpenGL ES");
    }

    glGenTextures(1, &slot.texture);
    glBindTexture(GL_TEXTURE_2D, slot.texture);
    egl.targetTexture(GL_TEXTURE_2D, slot.eglImage);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // The alpha of a core means nothing here.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void VulkanContext::destroyBuffer(Slot& slot) {
    if (slot.released) glDeleteSync(slot.released);
    if (slot.texture) glDeleteTextures(1, &slot.texture);
    if (slot.eglImage != EGL_NO_IMAGE_KHR) egl.destroyImage(eglGetCurrentDisplay(), slot.eglImage);
    if (slot.image) vk.vkDestroyImage(device, slot.image, nullptr);
    if (slot.memory) vk.vkFreeMemory(device, slot.memory, nullptr);
    if (slot.buffer) android.releaseBuffer(slot.buffer);
    slot.released = nullptr;
    slot.texture = 0;
    slot.eglImage = EGL_NO_IMAGE_KHR;
    slot.image = VK_NULL_HANDLE;
    slot.memory = VK_NULL_HANDLE;
    slot.buffer = nullptr;
}

void VulkanContext::resizeSlots(unsigned width, unsigned height) {
    if (bufferWidth == width && bufferHeight == height) return;

    LOGI("Vulkan: frames of %u x %u", width, height);
    glFinish();
    {
        std::lock_guard<std::mutex> guard(queueLock);
        vk.vkDeviceWaitIdle(device);
    }
    bufferWidth = width;
    bufferHeight = height;
    shownSlot = -1;
    for (auto& slot : slots) {
        destroyBuffer(slot);
        createBuffer(slot);
    }
}

void VulkanContext::waitForCopy(Slot& slot) {
    check(vk.vkWaitForFences(device, 1, &slot.copied, VK_TRUE, WAIT_TIMEOUT_NS), "wait for a copy");
}

void VulkanContext::waitForGlToFinishReading(Slot& slot) {
    if (!slot.released) return;
    GLenum result = glClientWaitSync(slot.released, GL_SYNC_FLUSH_COMMANDS_BIT, WAIT_TIMEOUT_NS);
    glDeleteSync(slot.released);
    slot.released = nullptr;
    if (result == GL_TIMEOUT_EXPIRED || result == GL_WAIT_FAILED) {
        throw std::runtime_error("Vulkan: OpenGL ES did not release a shared image");
    }
}

static VkImageMemoryBarrier barrierOf(VkImage image, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier barrier { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    return barrier;
}

void VulkanContext::copyToSlot(Slot& slot) {
    VkImage source = coreImage->create_info.image;

    VkCommandBufferBeginInfo beginInfo { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vk.vkBeginCommandBuffer(slot.commands, &beginInfo), "start a copy");

    std::array<VkImageMemoryBarrier, 2> before = {
        barrierOf(source, coreImage->image_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL),
        barrierOf(slot.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL),
    };
    before[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    before[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    before[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vk.vkCmdPipelineBarrier(
        slot.commands,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 0, nullptr, before.size(), before.data()
    );

    // A blit and not a copy: the image of the core can have another format.
    VkOffset3D end = { static_cast<int32_t>(bufferWidth), static_cast<int32_t>(bufferHeight), 1 };
    VkImageBlit region = {};
    region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.srcOffsets[1] = end;
    region.dstSubresource = region.srcSubresource;
    region.dstOffsets[1] = end;
    vk.vkCmdBlitImage(
        slot.commands,
        source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        slot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &region, VK_FILTER_NEAREST
    );

    std::array<VkImageMemoryBarrier, 2> after = {
        barrierOf(source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, coreImage->image_layout),
        barrierOf(slot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL),
    };
    after[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    after[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    after[1].srcQueueFamilyIndex = queueFamily;
    after[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT;
    vk.vkCmdPipelineBarrier(
        slot.commands,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
        0, 0, nullptr, 0, nullptr, after.size(), after.data()
    );
    check(vk.vkEndCommandBuffer(slot.commands), "end a copy");

    VkSubmitInfo submitInfo { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &slot.commands;
    if (gpuWaitsForCopy) {
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &slot.readable;
    }

    std::lock_guard<std::mutex> guard(queueLock);
    check(vk.vkResetFences(device, 1, &slot.copied), "reset a fence");
    check(vk.vkQueueSubmit(queue, 1, &submitInfo, slot.copied), "submit a copy");
}

/** Makes the GPU wait for the copy before it draws the texture, or this thread when the device cannot. */
void VulkanContext::waitForCopyInGl(Slot& slot) {
    if (!gpuWaitsForCopy) {
        waitForCopy(slot);
        return;
    }

    VkSemaphoreGetFdInfoKHR info { VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR };
    info.semaphore = slot.readable;
    info.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
    int fd = -1;
    check(vk.vkGetSemaphoreFdKHR(device, &info, &fd), "share the end of a copy");
    // No descriptor: the copy is already done.
    if (fd < 0) return;

    auto display = eglGetCurrentDisplay();
    const EGLint attributes[] = { EGL_SYNC_NATIVE_FENCE_FD_ANDROID, fd, EGL_NONE };
    EGLSyncKHR sync = egl.createSync(display, EGL_SYNC_NATIVE_FENCE_ANDROID, attributes);
    if (sync == EGL_NO_SYNC_KHR) {
        close(fd);
        waitForCopy(slot);
        return;
    }
    egl.waitSync(display, sync, 0);
    egl.destroySync(display, sync);
}

void VulkanContext::presentFrame(unsigned width, unsigned height) {
    if (!coreImage || failed) return;

    auto& slot = slots[currentSlot];
    try {
        waitForCopy(slot);
        resizeSlots(width, height);
        waitForGlToFinishReading(slot);
        copyToSlot(slot);
        waitForCopyInGl(slot);
    } catch (const std::exception& exception) {
        fail(exception.what());
        return;
    }

    if (shownSlot >= 0) {
        slots[shownSlot].released = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }
    shownSlot = static_cast<int>(currentSlot);
    currentSlot = (currentSlot + 1) % SLOT_COUNT;
}

void VulkanContext::fail(const char* reason) {
    LOGE("Vulkan stopped working: %s", reason);
    failed = true;
    shownSlot = -1;
}

bool VulkanContext::hasFailed() const {
    return failed;
}

GLuint VulkanContext::getTexture() const {
    if (shownSlot < 0) return 0;
    return slots[shownSlot].texture;
}

void VulkanContext::setImage(void* handle, const retro_vulkan_image* image, uint32_t, const VkSemaphore*, uint32_t) {
    static_cast<VulkanContext*>(handle)->coreImage = image;
}

uint32_t VulkanContext::getSyncIndex(void* handle) {
    return static_cast<VulkanContext*>(handle)->currentSlot;
}

uint32_t VulkanContext::getSyncIndexMask(void*) {
    return (1u << SLOT_COUNT) - 1;
}

void VulkanContext::waitSyncIndex(void* handle) {
    auto* self = static_cast<VulkanContext*>(handle);
    if (self->failed) return;
    try {
        self->waitForCopy(self->slots[self->currentSlot]);
    } catch (const std::exception& exception) {
        self->fail(exception.what());
    }
}

void VulkanContext::setCommandBuffers(void*, uint32_t, const VkCommandBuffer*) {
    LOGE("Vulkan: command buffers submitted by the app are not supported");
}

void VulkanContext::lockQueue(void* handle) {
    static_cast<VulkanContext*>(handle)->queueLock.lock();
}

void VulkanContext::unlockQueue(void* handle) {
    static_cast<VulkanContext*>(handle)->queueLock.unlock();
}

void VulkanContext::setSignalSemaphore(void*, VkSemaphore) {
    LOGE("Vulkan: a semaphore signalled by the app is not supported");
}

} //namespace libretrodroid
