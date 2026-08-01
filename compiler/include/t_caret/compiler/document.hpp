#pragma once

#include <t_caret/compiler/script.hpp>

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace t_caret::compiler {

struct UiColor {
    float red{};
    float green{};
    float blue{};
    float alpha{1.0F};
};

struct UiRect {
    float x{};
    float y{};
    float width{};
    float height{};
};

struct UiVec3 {
    float x{};
    float y{};
    float z{};
};

struct UiMesh3D {
    UiVec3 position{};
    UiVec3 rotation_degrees{};
    UiVec3 spin_degrees_per_second{};
    UiVec3 scale{1.0F, 1.0F, 1.0F};
    UiColor color{0.43F, 0.36F, 0.98F, 1.0F};
};

struct UiScene3D {
    UiVec3 camera{0.0F, 1.5F, 6.0F};
    UiVec3 target{};
    float field_of_view_degrees{55.0F};
    std::vector<UiMesh3D> cubes{};
};

struct UiFont {
    std::string name{};
    std::string family{};
    std::string source{};
    int weight{400};
    bool italic{false};
};

enum class UiElementKind {
    Panel,
    Text,
    Button,
};

struct UiElement {
    UiElementKind kind{UiElementKind::Panel};
    std::string content{};
    UiRect bounds{};
    UiColor background{};
    UiColor foreground{1.0F, 1.0F, 1.0F, 1.0F};
    float font_size{16.0F};
    std::string font{};
    std::string on_click{};
    std::vector<UiElement> children{};
};

struct UiDocument {
    std::string title{"T_Caret"};
    float viewport_width{960.0F};
    float viewport_height{600.0F};
    UiColor background{0.05F, 0.07F, 0.12F, 1.0F};
    std::optional<UiScene3D> scene_3d{};
    std::vector<UiFont> fonts{};
    std::vector<UiElement> elements{};
    std::shared_ptr<const ScriptProgram> script{};
};

class ParseError final : public std::runtime_error {
public:
    ParseError(std::string message, std::size_t line, std::size_t column);

    [[nodiscard]] std::size_t line() const noexcept { return line_; }
    [[nodiscard]] std::size_t column() const noexcept { return column_; }

private:
    std::size_t line_{};
    std::size_t column_{};
};

[[nodiscard]] UiDocument parse_ui_document(std::string_view source);

} // namespace t_caret::compiler
