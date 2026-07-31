#include <t_caret/engine/renderer.hpp>

#include <cstdlib>
#include <exception>
#include <iostream>

int main() {
    try {
        auto renderer = t_caret::engine::VulkanRenderer::create();
        if (renderer.instance() == VK_NULL_HANDLE || renderer.physical_device() == VK_NULL_HANDLE ||
            renderer.device() == VK_NULL_HANDLE || renderer.graphics_queue() == VK_NULL_HANDLE ||
            renderer.physical_device_name().empty()) {
            std::cerr << "Renderer initialization returned an incomplete Vulkan context\n";
            return EXIT_FAILURE;
        }
    } catch (const std::exception& error) {
        std::cerr << "Renderer initialization failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
