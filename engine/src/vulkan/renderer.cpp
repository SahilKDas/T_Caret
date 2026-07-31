#include <t_caret/engine/renderer.hpp>

#include <algorithm>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace t_caret::engine {
namespace {

constexpr std::string_view validation_layer = "VK_LAYER_KHRONOS_validation";

[[noreturn]] void throw_vulkan_error(std::string_view operation, VkResult result) {
    throw std::runtime_error{
        std::string{operation} + " failed with VkResult " + std::to_string(result)};
}

void check(VkResult result, std::string_view operation) {
    if (result != VK_SUCCESS) {
        throw_vulkan_error(operation, result);
    }
}

template <typename Property, typename Enumerate>
[[nodiscard]] std::vector<Property> enumerate(Enumerate&& operation,
                                               std::string_view operation_name) {
    std::uint32_t count = 0;
    check(operation(&count, nullptr), operation_name);

    std::vector<Property> properties(count);
    while (count != 0) {
        const VkResult result = operation(&count, properties.data());
        if (result == VK_SUCCESS) {
            properties.resize(count);
            return properties;
        }
        if (result != VK_INCOMPLETE) {
            throw_vulkan_error(operation_name, result);
        }
        properties.resize(count);
    }
    return properties;
}

[[nodiscard]] bool has_layer(std::string_view requested) {
    const auto layers = enumerate<VkLayerProperties>(
        [](std::uint32_t* count, VkLayerProperties* values) {
            return vkEnumerateInstanceLayerProperties(count, values);
        },
        "vkEnumerateInstanceLayerProperties");

    return std::ranges::any_of(layers, [requested](const VkLayerProperties& layer) {
        return requested == layer.layerName;
    });
}

void validate_instance_extensions(const std::vector<std::string>& requested) {
    const auto extensions = enumerate<VkExtensionProperties>(
        [](std::uint32_t* count, VkExtensionProperties* values) {
            return vkEnumerateInstanceExtensionProperties(nullptr, count, values);
        },
        "vkEnumerateInstanceExtensionProperties");

    for (const auto& name : requested) {
        const bool available =
            std::ranges::any_of(extensions, [&name](const VkExtensionProperties& extension) {
                return name == extension.extensionName;
            });
        if (!available) {
            throw std::runtime_error{"Required Vulkan instance extension is unavailable: " + name};
        }
    }
}

[[nodiscard]] bool supports_device_extensions(
    VkPhysicalDevice physical_device,
    const std::vector<std::string>& requested) {
    const auto extensions = enumerate<VkExtensionProperties>(
        [physical_device](std::uint32_t* count, VkExtensionProperties* values) {
            return vkEnumerateDeviceExtensionProperties(physical_device, nullptr, count, values);
        },
        "vkEnumerateDeviceExtensionProperties");

    return std::ranges::all_of(requested, [&extensions](const std::string& name) {
        return std::ranges::any_of(
            extensions, [&name](const VkExtensionProperties& extension) {
                return name == extension.extensionName;
            });
    });
}

struct QueueFamilies {
    std::uint32_t graphics{};
    std::uint32_t present{};
};

[[nodiscard]] std::optional<QueueFamilies> queue_families(VkPhysicalDevice physical_device,
                                                           VkSurfaceKHR surface) {
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical_device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical_device, &count, families.data());

    std::optional<std::uint32_t> graphics;
    std::optional<std::uint32_t> present;
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto& family = families[index];
        if (family.queueCount > 0 && (family.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0U) {
            graphics = index;
        }
        if (surface == VK_NULL_HANDLE) {
            present = graphics;
        } else if (family.queueCount > 0) {
            VkBool32 supported = VK_FALSE;
            check(vkGetPhysicalDeviceSurfaceSupportKHR(physical_device, index, surface, &supported),
                  "vkGetPhysicalDeviceSurfaceSupportKHR");
            if (supported == VK_TRUE) {
                present = index;
            }
        }
        if (graphics && present && (*graphics == *present || surface == VK_NULL_HANDLE)) {
            return QueueFamilies{*graphics, *present};
        }
    }
    if (graphics && present) {
        return QueueFamilies{*graphics, *present};
    }
    return {};
}

[[nodiscard]] int device_score(const VkPhysicalDeviceProperties& properties) noexcept {
    switch (properties.deviceType) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
        return 3'000;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        return 2'000;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
        return 1'000;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
        return 100;
    default:
        return 0;
    }
}

struct DeviceCandidate {
    VkPhysicalDevice physical_device{VK_NULL_HANDLE};
    VkPhysicalDeviceProperties properties{};
    QueueFamilies queues{};
    int score{std::numeric_limits<int>::min()};
};

[[nodiscard]] DeviceCandidate select_physical_device(
    VkInstance instance,
    VkSurfaceKHR surface,
    std::uint32_t required_api_version,
    const std::vector<std::string>& required_extensions) {
    const auto devices = enumerate<VkPhysicalDevice>(
        [instance](std::uint32_t* count, VkPhysicalDevice* values) {
            return vkEnumeratePhysicalDevices(instance, count, values);
        },
        "vkEnumeratePhysicalDevices");

    DeviceCandidate best{};
    for (const auto device : devices) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(device, &properties);
        const auto queues = queue_families(device, surface);
        if (properties.apiVersion < required_api_version || !queues ||
            !supports_device_extensions(device, required_extensions)) {
            continue;
        }

        const int score = device_score(properties);
        if (best.physical_device == VK_NULL_HANDLE || score > best.score) {
            best = DeviceCandidate{device, properties, *queues, score};
        }
    }

    if (best.physical_device == VK_NULL_HANDLE) {
        throw std::runtime_error{
            "No Vulkan physical device satisfies the API, graphics queue, and extension requirements"};
    }
    return best;
}

[[nodiscard]] std::vector<const char*> c_strings(const std::vector<std::string>& values) {
    std::vector<const char*> result;
    result.reserve(values.size());
    for (const auto& value : values) {
        result.push_back(value.c_str());
    }
    return result;
}

} // namespace

VulkanRenderer VulkanRenderer::create(const RendererConfig& config) {
    VulkanRenderer renderer;
    renderer.initialize(config);
    return renderer;
}

VulkanRenderer::~VulkanRenderer() noexcept {
    reset();
}

VulkanRenderer::VulkanRenderer(VulkanRenderer&& other) noexcept
    : instance_(std::exchange(other.instance_, VK_NULL_HANDLE)),
      physical_device_(std::exchange(other.physical_device_, VK_NULL_HANDLE)),
      device_(std::exchange(other.device_, VK_NULL_HANDLE)),
      surface_(std::exchange(other.surface_, VK_NULL_HANDLE)),
      graphics_queue_(std::exchange(other.graphics_queue_, VK_NULL_HANDLE)),
      present_queue_(std::exchange(other.present_queue_, VK_NULL_HANDLE)),
      graphics_queue_family_(std::exchange(other.graphics_queue_family_, 0)),
      present_queue_family_(std::exchange(other.present_queue_family_, 0)),
      physical_device_name_(std::move(other.physical_device_name_)) {}

VulkanRenderer& VulkanRenderer::operator=(VulkanRenderer&& other) noexcept {
    if (this == &other) {
        return *this;
    }

    reset();
    instance_ = std::exchange(other.instance_, VK_NULL_HANDLE);
    physical_device_ = std::exchange(other.physical_device_, VK_NULL_HANDLE);
    device_ = std::exchange(other.device_, VK_NULL_HANDLE);
    surface_ = std::exchange(other.surface_, VK_NULL_HANDLE);
    graphics_queue_ = std::exchange(other.graphics_queue_, VK_NULL_HANDLE);
    present_queue_ = std::exchange(other.present_queue_, VK_NULL_HANDLE);
    graphics_queue_family_ = std::exchange(other.graphics_queue_family_, 0);
    present_queue_family_ = std::exchange(other.present_queue_family_, 0);
    physical_device_name_ = std::move(other.physical_device_name_);
    return *this;
}

void VulkanRenderer::initialize(const RendererConfig& config) {
    if (config.application_name.empty() || config.engine_name.empty()) {
        throw std::invalid_argument{"Vulkan application and engine names must not be empty"};
    }

    std::uint32_t loader_api_version = VK_API_VERSION_1_0;
    const auto enumerate_instance_version = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
        vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceVersion"));
    if (enumerate_instance_version != nullptr) {
        check(enumerate_instance_version(&loader_api_version), "vkEnumerateInstanceVersion");
    }
    if (loader_api_version < config.api_version) {
        throw std::runtime_error{"The Vulkan loader does not support the requested API version"};
    }

    validate_instance_extensions(config.required_instance_extensions);
    if (config.enable_validation && !has_layer(validation_layer)) {
        throw std::runtime_error{"Requested Vulkan validation layer is unavailable"};
    }

    const auto instance_extensions = c_strings(config.required_instance_extensions);
    const char* validation_layer_name = validation_layer.data();
    const VkApplicationInfo application_info{
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pNext = nullptr,
        .pApplicationName = config.application_name.c_str(),
        .applicationVersion = config.application_version,
        .pEngineName = config.engine_name.c_str(),
        .engineVersion = config.engine_version,
        .apiVersion = config.api_version,
    };
    const VkInstanceCreateInfo instance_create_info{
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .pApplicationInfo = &application_info,
        .enabledLayerCount = config.enable_validation ? 1U : 0U,
        .ppEnabledLayerNames = config.enable_validation ? &validation_layer_name : nullptr,
        .enabledExtensionCount = static_cast<std::uint32_t>(instance_extensions.size()),
        .ppEnabledExtensionNames = instance_extensions.data(),
    };
    check(vkCreateInstance(&instance_create_info, nullptr, &instance_), "vkCreateInstance");

    if (config.surface_factory) {
        surface_ = config.surface_factory(instance_);
        if (surface_ == VK_NULL_HANDLE) {
            throw std::runtime_error{"The Vulkan surface factory returned VK_NULL_HANDLE"};
        }
    }

    const auto candidate = select_physical_device(
        instance_, surface_, config.api_version, config.required_device_extensions);
    physical_device_ = candidate.physical_device;
    graphics_queue_family_ = candidate.queues.graphics;
    present_queue_family_ = candidate.queues.present;
    physical_device_name_ = candidate.properties.deviceName;

    constexpr float queue_priority = 1.0F;
    std::vector<VkDeviceQueueCreateInfo> queue_create_infos;
    queue_create_infos.push_back(VkDeviceQueueCreateInfo{
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .queueFamilyIndex = graphics_queue_family_,
        .queueCount = 1,
        .pQueuePriorities = &queue_priority,
    });
    if (present_queue_family_ != graphics_queue_family_) {
        queue_create_infos.push_back(VkDeviceQueueCreateInfo{
            .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .queueFamilyIndex = present_queue_family_,
            .queueCount = 1,
            .pQueuePriorities = &queue_priority,
        });
    }
    const auto device_extensions = c_strings(config.required_device_extensions);
    const VkPhysicalDeviceFeatures enabled_features{};
    const VkDeviceCreateInfo device_create_info{
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .queueCreateInfoCount = static_cast<std::uint32_t>(queue_create_infos.size()),
        .pQueueCreateInfos = queue_create_infos.data(),
        .enabledLayerCount = 0,
        .ppEnabledLayerNames = nullptr,
        .enabledExtensionCount = static_cast<std::uint32_t>(device_extensions.size()),
        .ppEnabledExtensionNames = device_extensions.data(),
        .pEnabledFeatures = &enabled_features,
    };
    check(vkCreateDevice(physical_device_, &device_create_info, nullptr, &device_),
          "vkCreateDevice");
    vkGetDeviceQueue(device_, graphics_queue_family_, 0, &graphics_queue_);
    vkGetDeviceQueue(device_, present_queue_family_, 0, &present_queue_);
}

void VulkanRenderer::reset() noexcept {
    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
    }
    if (surface_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
    }

    instance_ = VK_NULL_HANDLE;
    physical_device_ = VK_NULL_HANDLE;
    device_ = VK_NULL_HANDLE;
    surface_ = VK_NULL_HANDLE;
    graphics_queue_ = VK_NULL_HANDLE;
    present_queue_ = VK_NULL_HANDLE;
    graphics_queue_family_ = 0;
    present_queue_family_ = 0;
    physical_device_name_.clear();
}

} // namespace t_caret::engine
