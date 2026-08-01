#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace t_caret::engine {

struct Color {
    float red{};
    float green{};
    float blue{};
    float alpha{1.0F};
};

struct Rectangle {
    float x{};
    float y{};
    float width{};
    float height{};
    Color color{};
};

struct TextRun {
    float x{};
    float y{};
    float size{16.0F};
    Color color{1.0F, 1.0F, 1.0F, 1.0F};
    std::string text{};
    std::string font{};
};

struct FontResource {
    std::string name{};
    std::string family{};
    std::filesystem::path source{};
    int weight{400};
    bool italic{false};
};

struct Vector3 {
    float x{};
    float y{};
    float z{};
};

struct Cube3D {
    Vector3 position{};
    Vector3 rotation_degrees{};
    Vector3 spin_degrees_per_second{};
    Vector3 scale{1.0F, 1.0F, 1.0F};
    Color color{0.43F, 0.36F, 0.98F, 1.0F};
};

struct Scene3D {
    Vector3 camera{0.0F, 1.5F, 6.0F};
    Vector3 target{};
    float field_of_view_degrees{55.0F};
    std::vector<Cube3D> cubes{};
};

struct ButtonRegion {
    Rectangle bounds{};
    std::size_t rectangle_index{};
    std::string action{};
    Color normal_color{};
    Color hover_color{};
    Color pressed_color{};
};

struct Scene {
    float width{960.0F};
    float height{600.0F};
    Color clear_color{0.05F, 0.07F, 0.12F, 1.0F};
    std::optional<Scene3D> scene_3d{};
    std::vector<Rectangle> rectangles{};
    std::vector<TextRun> text_runs{};
    std::vector<FontResource> fonts{};
    std::vector<ButtonRegion> buttons{};
};

struct BrowserOptions {
    std::filesystem::path shader_directory{};
    bool visible{true};
    std::size_t frame_limit{0};
    std::function<void(std::string_view)> action_handler{};
    std::function<Scene()> scene_provider{};
};

class VulkanBrowser final {
public:
    void run(const Scene& scene, const std::string& title, const BrowserOptions& options) const;
};

} // namespace t_caret::engine
