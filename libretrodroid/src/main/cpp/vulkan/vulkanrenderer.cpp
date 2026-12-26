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

#include "vulkanrenderer.h"

namespace libretrodroid {

VulkanRenderer::VulkanRenderer(VulkanContext& vulkan, ShaderManager::Chain shaders)
    : vulkan(vulkan), shaders(std::move(shaders)) {}

/** The core draws to its own Vulkan images. */
uintptr_t VulkanRenderer::getFramebuffer() {
    return 0;
}

uintptr_t VulkanRenderer::getTexture() {
    return vulkan.getTexture();
}

/** The size of the images is the one each frame comes with. */
void VulkanRenderer::updateRenderedResolution(unsigned, unsigned) {}

void VulkanRenderer::setPixelFormat(int) {}

void VulkanRenderer::onNewFrame(const void* data, unsigned width, unsigned height, size_t pitch) {
    auto previousSize = lastFrameSize;
    Renderer::onNewFrame(data, width, height, pitch);
    vulkan.presentFrame(width, height);
    if (!passes || lastFrameSize != previousSize) {
        buildPasses();
    }
    updateTextureFilter();
}

void VulkanRenderer::setShaders(ShaderManager::Chain newShaders) {
    if (newShaders == shaders) return;

    shaders = std::move(newShaders);
    if (passes) {
        buildPasses();
        updateTextureFilter();
    }
}

void VulkanRenderer::buildPasses() {
    if (passes) {
        for (auto& pass : *passes) {
            ES3Utils::deleteFramebuffer(std::move(pass));
        }
    }
    passes = ES3Utils::buildShaderPasses(lastFrameSize.first, lastFrameSize.second, shaders);
}

void VulkanRenderer::updateTextureFilter() {
    GLint filter = shaders.linearTexture ? GL_LINEAR : GL_NEAREST;
    glBindTexture(GL_TEXTURE_2D, vulkan.getTexture());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glBindTexture(GL_TEXTURE_2D, 0);
}

Renderer::PassData VulkanRenderer::getPassData(unsigned int layer) {
    PassData result;
    if (!passes) return result;

    if (layer < passes->size()) {
        auto& pass = passes->at(layer);
        result.framebuffer = pass->framebuffer;
        result.width = pass->width;
        result.height = pass->height;
    }
    if (layer > 0 && layer <= passes->size()) {
        result.texture = passes->at(layer - 1)->texture;
    }
    return result;
}

} //namespace libretrodroid
