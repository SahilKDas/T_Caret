#include <t_caret/compiler/document.hpp>
#include <t_caret/engine/browser.hpp>

#include <charconv>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

[[nodiscard]] t_caret::engine::Color convert(t_caret::compiler::UiColor color) noexcept {
    return {color.red, color.green, color.blue, color.alpha};
}

[[nodiscard]] t_caret::engine::Vector3 convert(t_caret::compiler::UiVec3 value) noexcept {
    return {value.x, value.y, value.z};
}

[[nodiscard]] t_caret::engine::Color tint(t_caret::engine::Color color, float amount) noexcept {
    color.red = std::clamp(color.red + amount, 0.0F, 1.0F);
    color.green = std::clamp(color.green + amount, 0.0F, 1.0F);
    color.blue = std::clamp(color.blue + amount, 0.0F, 1.0F);
    return color;
}

void append_element(t_caret::engine::Scene& scene, const t_caret::compiler::UiElement& element,
                    float parent_x, float parent_y,
                    const t_caret::compiler::ScriptRuntime& runtime) {
    const float x = parent_x + element.bounds.x;
    const float y = parent_y + element.bounds.y;
    using enum t_caret::compiler::UiElementKind;
    switch (element.kind) {
    case Panel:
        scene.rectangles.push_back(
            {x, y, element.bounds.width, element.bounds.height, convert(element.background)});
        for (const auto& child : element.children) {
            append_element(scene, child, x, y, runtime);
        }
        break;
    case Text:
        scene.text_runs.push_back(
            {x, y, element.font_size, convert(element.foreground),
             runtime.interpolate(element.content), element.font});
        break;
    case Button: {
        const auto normal = convert(element.background);
        const std::size_t rectangle_index = scene.rectangles.size();
        scene.rectangles.push_back(
            {x, y, element.bounds.width, element.bounds.height, normal});
        const std::string content = runtime.interpolate(element.content);
        const float text_width = static_cast<float>(content.size()) * element.font_size *
                                 (6.0F / 7.0F);
        scene.text_runs.push_back({x + (element.bounds.width - text_width) * 0.5F,
                                   y + (element.bounds.height - element.font_size) * 0.5F,
                                   element.font_size, convert(element.foreground), content,
                                   element.font});
        if (!element.on_click.empty()) {
            scene.buttons.push_back({{x, y, element.bounds.width, element.bounds.height, normal},
                                     rectangle_index, element.on_click, normal,
                                     tint(normal, 0.10F), tint(normal, -0.10F)});
        }
        break;
    }
    }
}

[[nodiscard]] t_caret::engine::Scene build_scene(
    const t_caret::compiler::UiDocument& document, const std::filesystem::path& document_directory,
    const t_caret::compiler::ScriptRuntime& runtime) {
    t_caret::engine::Scene scene;
    scene.width = document.viewport_width;
    scene.height = document.viewport_height;
    scene.clear_color = convert(document.background);
    scene.fonts.reserve(document.fonts.size());
    for (const auto& font : document.fonts) {
        std::filesystem::path source = font.source;
        if (!source.empty() && source.is_relative()) {
            source = document_directory / source;
        }
        scene.fonts.push_back(
            {font.name, font.family, std::move(source), font.weight, font.italic});
    }
    if (document.scene_3d) {
        t_caret::engine::Scene3D scene_3d;
        scene_3d.camera = convert(document.scene_3d->camera);
        scene_3d.target = convert(document.scene_3d->target);
        scene_3d.field_of_view_degrees = document.scene_3d->field_of_view_degrees;
        scene_3d.cubes.reserve(document.scene_3d->cubes.size());
        for (const auto& cube : document.scene_3d->cubes) {
            scene_3d.cubes.push_back({convert(cube.position), convert(cube.rotation_degrees),
                                     convert(cube.spin_degrees_per_second), convert(cube.scale),
                                     convert(cube.color)});
        }
        scene.scene_3d = std::move(scene_3d);
    }
    for (const auto& element : document.elements) {
        append_element(scene, element, 0.0F, 0.0F, runtime);
    }
    return scene;
}

[[nodiscard]] std::string read_file(const std::filesystem::path& path) {
    std::ifstream stream{path, std::ios::binary};
    if (!stream) {
        throw std::runtime_error{"Unable to open T_Caret document: " + path.string()};
    }
    return {std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
}

[[nodiscard]] std::size_t frame_count(std::string_view value) {
    std::size_t result{};
    const auto [end, error] =
        std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size()) {
        throw std::invalid_argument{"Invalid --frames value"};
    }
    return result;
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::filesystem::path document_path{T_CARET_EXAMPLE_DOCUMENT};
        t_caret::engine::BrowserOptions options;
        options.shader_directory = T_CARET_SHADER_DIRECTORY;

        for (int index = 1; index < argc; ++index) {
            const std::string_view argument{argv[index]};
            if (argument == "--hidden") {
                options.visible = false;
            } else if (argument.starts_with("--frames=")) {
                options.frame_limit = frame_count(argument.substr(9));
            } else {
                document_path = argument;
            }
        }

        const auto document = t_caret::compiler::parse_ui_document(read_file(document_path));
        t_caret::compiler::ScriptRuntime script{document.script};
        const auto scene = build_scene(document, document_path.parent_path(), script);
        options.action_handler = [&script](std::string_view action) { script.invoke(action); };
        options.scene_provider = [&document, &document_path, &script] {
            return build_scene(document, document_path.parent_path(), script);
        };
        t_caret::engine::VulkanBrowser{}.run(scene, document.title, options);
    } catch (const t_caret::compiler::ParseError& error) {
        std::cerr << "T_Caret parse error at " << error.line() << ':' << error.column() << ": "
                  << error.what() << '\n';
        return EXIT_FAILURE;
    } catch (const t_caret::compiler::ScriptError& error) {
        std::cerr << "T_Caret script error at " << error.line() << ':' << error.column() << ": "
                  << error.what() << '\n';
        return EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::cerr << "T_Caret browser error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
