#include <t_caret/compiler/document.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>

int main() {
    constexpr std::string_view source = R"tc(
app "test" {
    state count: Int = 0
    state metadata: Json =
        { label: "test", enabled: true }
    func bump() {
        count += 1
    }
    font "body" {
        family: "Segoe UI";
        weight: 500;
        italic: false;
    }
    viewport: [640, 480];
    background: "#102030";
    panel {
        bounds: [10, 20, 300, 200];
        background: "#405060FF";
        text "hello \(count)" { position: [8, 9]; size: 20; color: "#FFFFFF"; font: "body"; }
        button "increment" {
            bounds: [8, 50, 120, 40];
            background: "#4050A0";
            on click {
                bump()
            }
        }
    }
    scene3d {
        camera: [0, 2, 6];
        target: [0, 0, 0];
        fov: 60;
        cube {
            position: [-1, 0, 0];
            rotation: [10, 20, 30];
            spin: [0, 30, 0];
            scale: [1, 2, 1];
            color: "#8060FF";
        }
    }
})tc";
    try {
        const auto document = t_caret::compiler::parse_ui_document(source);
        if (document.title != "test" || document.viewport_width != 640.0F ||
            document.elements.size() != 1 || document.elements[0].children.size() != 2 ||
            document.elements[0].children[0].content != R"(hello \(count))" || !document.scene_3d ||
            document.scene_3d->cubes.size() != 1 ||
            document.scene_3d->cubes[0].position.x != -1.0F || document.fonts.size() != 1 ||
            document.fonts[0].family != "Segoe UI" ||
            document.elements[0].children[0].font != "body" ||
            document.elements[0].children[1].on_click.empty() || !document.script) {
            std::cerr << "Parsed document did not preserve its typed structure\n";
            return EXIT_FAILURE;
        }
        t_caret::compiler::ScriptRuntime runtime{document.script};
        runtime.invoke(document.elements[0].children[1].on_click);
        if (runtime.value("count") != "1" || runtime.value("metadata.label") != "test" ||
            runtime.interpolate(document.elements[0].children[0].content) != "hello 1") {
            std::cerr << "Click handler did not update document state\n";
            return EXIT_FAILURE;
        }
    } catch (const std::exception& error) {
        std::cerr << "Unexpected parser failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
