#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace t_caret::engine {

struct RendererConfig {
    std::string application_name{"T_Caret"};
    std::uint32_t application_version{VK_MAKE_API_VERSION(0, 0, 1, 0)};
    std::string engine_name{"T_Caret Engine"};
    std::uint32_t engine_version{VK_MAKE_API_VERSION(0, 0, 1, 0)};
    std::uint32_t api_version{VK_API_VERSION_1_2};
    bool enable_validation{false};
    std::vector<std::string> required_instance_extensions{};
    std::vector<std::string> required_device_extensions{};
    std::function<VkSurfaceKHR(VkInstance)> surface_factory{};
};

class VulkanRenderer final {
public:
    [[nodiscard]] static VulkanRenderer create(const RendererConfig& config = {});

    ~VulkanRenderer() noexcept;

    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;
    VulkanRenderer(VulkanRenderer&& other) noexcept;
    VulkanRenderer& operator=(VulkanRenderer&& other) noexcept;

    [[nodiscard]] VkInstance instance() const noexcept { return instance_; }
    [[nodiscard]] VkPhysicalDevice physical_device() const noexcept { return physical_device_; }
    [[nodiscard]] VkDevice device() const noexcept { return device_; }
    [[nodiscard]] VkSurfaceKHR surface() const noexcept { return surface_; }
    [[nodiscard]] VkQueue graphics_queue() const noexcept { return graphics_queue_; }
    [[nodiscard]] VkQueue present_queue() const noexcept { return present_queue_; }
    [[nodiscard]] std::uint32_t graphics_queue_family() const noexcept {
        return graphics_queue_family_;
    }
    [[nodiscard]] std::uint32_t present_queue_family() const noexcept {
        return present_queue_family_;
    }
    [[nodiscard]] const std::string& physical_device_name() const noexcept {
        return physical_device_name_;
    }

private:
    VulkanRenderer() noexcept = default;

    void initialize(const RendererConfig& config);
    void reset() noexcept;

    VkInstance instance_{VK_NULL_HANDLE};
    VkPhysicalDevice physical_device_{VK_NULL_HANDLE};
    VkDevice device_{VK_NULL_HANDLE};
    VkSurfaceKHR surface_{VK_NULL_HANDLE};
    VkQueue graphics_queue_{VK_NULL_HANDLE};
    VkQueue present_queue_{VK_NULL_HANDLE};
    std::uint32_t graphics_queue_family_{0};
    std::uint32_t present_queue_family_{0};
    std::string physical_device_name_{};
};

} // namespace t_caret::engine
