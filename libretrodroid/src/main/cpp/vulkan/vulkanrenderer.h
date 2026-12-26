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

#ifndef LIBRETRODROID_VULKANRENDERER_H
#define LIBRETRODROID_VULKANRENDERER_H

#include "../renderers/renderer.h"
#include "../renderers/es3/es3utils.h"
#include "vulkancontext.h"

namespace libretrodroid {

/** Shows the frames of a core that renders with Vulkan, through the shaders of the other renderers. */
class VulkanRenderer : public Renderer {
public:
    VulkanRenderer(VulkanContext& vulkan, ShaderManager::Chain shaders);

    uintptr_t getFramebuffer() override;
    uintptr_t getTexture() override;
    void updateRenderedResolution(unsigned width, unsigned height) override;
    void setPixelFormat(int pixelFormat) override;
    void onNewFrame(const void* data, unsigned width, unsigned height, size_t pitch) override;
    void setShaders(ShaderManager::Chain shaders) override;
    PassData getPassData(unsigned int layer) override;

private:
    void buildPasses();
    void updateTextureFilter();

    VulkanContext& vulkan;
    ShaderManager::Chain shaders;
    std::unique_ptr<ES3Utils::Framebuffers> passes;
};

} //namespace libretrodroid

#endif //LIBRETRODROID_VULKANRENDERER_H
