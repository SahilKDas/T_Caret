#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
#endif

#include <t_caret/engine/browser.hpp>
#include <t_caret/engine/renderer.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace t_caret::engine {
namespace {

void check(VkResult result, std::string_view operation) {
    if (result != VK_SUCCESS) {
        throw std::runtime_error{std::string{operation} + " failed with VkResult " +
                                 std::to_string(result)};
    }
}

struct Vertex {
    float x{};
    float y{};
    float z{};
    float red{};
    float green{};
    float blue{};
    float alpha{};
    float normal_x{};
    float normal_y{};
    float normal_z{};
    float texture_u{};
    float texture_v{};
};

struct AtlasPlacement {
    float width{};
    float height{};
    float u0{};
    float v0{};
    float u1{};
    float v1{};
};

struct TextAtlas {
    std::uint32_t width{1};
    std::uint32_t height{1};
    std::vector<std::uint8_t> pixels{255};
    std::vector<AtlasPlacement> placements{};
};

struct Matrix4 {
    std::array<float, 16> values{};
};

struct PushConstants {
    Matrix4 view_projection{};
    Matrix4 model{};
};

struct MeshDraw {
    std::uint32_t first_vertex{};
    std::uint32_t vertex_count{};
    Cube3D cube{};
};

struct Geometry {
    std::vector<Vertex> vertices{};
    std::vector<MeshDraw> meshes{};
    std::uint32_t ui_first_vertex{};
    std::uint32_t ui_vertex_count{};
};

[[nodiscard]] constexpr Matrix4 identity_matrix() noexcept {
    Matrix4 result;
    result.values = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    return result;
}

[[nodiscard]] Matrix4 multiply(const Matrix4& left, const Matrix4& right) noexcept {
    Matrix4 result;
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            float value = 0.0F;
            for (std::size_t index = 0; index < 4; ++index) {
                value += left.values[index * 4 + row] * right.values[column * 4 + index];
            }
            result.values[column * 4 + row] = value;
        }
    }
    return result;
}

[[nodiscard]] Matrix4 translation(Vector3 value) noexcept {
    Matrix4 result = identity_matrix();
    result.values[12] = value.x;
    result.values[13] = value.y;
    result.values[14] = value.z;
    return result;
}

[[nodiscard]] Matrix4 scaling(Vector3 value) noexcept {
    Matrix4 result = identity_matrix();
    result.values[0] = value.x;
    result.values[5] = value.y;
    result.values[10] = value.z;
    return result;
}

[[nodiscard]] Matrix4 rotation_x(float radians) noexcept {
    Matrix4 result = identity_matrix();
    result.values[5] = std::cos(radians);
    result.values[6] = std::sin(radians);
    result.values[9] = -std::sin(radians);
    result.values[10] = std::cos(radians);
    return result;
}

[[nodiscard]] Matrix4 rotation_y(float radians) noexcept {
    Matrix4 result = identity_matrix();
    result.values[0] = std::cos(radians);
    result.values[2] = -std::sin(radians);
    result.values[8] = std::sin(radians);
    result.values[10] = std::cos(radians);
    return result;
}

[[nodiscard]] Matrix4 rotation_z(float radians) noexcept {
    Matrix4 result = identity_matrix();
    result.values[0] = std::cos(radians);
    result.values[1] = std::sin(radians);
    result.values[4] = -std::sin(radians);
    result.values[5] = std::cos(radians);
    return result;
}

[[nodiscard]] Vector3 subtract(Vector3 left, Vector3 right) noexcept {
    return {left.x - right.x, left.y - right.y, left.z - right.z};
}

[[nodiscard]] float dot(Vector3 left, Vector3 right) noexcept {
    return left.x * right.x + left.y * right.y + left.z * right.z;
}

[[nodiscard]] Vector3 cross(Vector3 left, Vector3 right) noexcept {
    return {left.y * right.z - left.z * right.y, left.z * right.x - left.x * right.z,
            left.x * right.y - left.y * right.x};
}

[[nodiscard]] Vector3 normalize(Vector3 value) {
    const float length = std::sqrt(dot(value, value));
    if (length <= 0.00001F) {
        throw std::invalid_argument{"Camera position and target must differ"};
    }
    return {value.x / length, value.y / length, value.z / length};
}

[[nodiscard]] Matrix4 look_at(Vector3 eye, Vector3 target) {
    const Vector3 forward = normalize(subtract(target, eye));
    const Vector3 side = normalize(cross(forward, {0.0F, 1.0F, 0.0F}));
    const Vector3 up = cross(side, forward);
    Matrix4 result = identity_matrix();
    result.values[0] = side.x;
    result.values[4] = side.y;
    result.values[8] = side.z;
    result.values[1] = up.x;
    result.values[5] = up.y;
    result.values[9] = up.z;
    result.values[2] = -forward.x;
    result.values[6] = -forward.y;
    result.values[10] = -forward.z;
    result.values[12] = -dot(side, eye);
    result.values[13] = -dot(up, eye);
    result.values[14] = dot(forward, eye);
    return result;
}

[[nodiscard]] Matrix4 perspective(float field_of_view_radians, float aspect, float near_plane,
                                  float far_plane) noexcept {
    Matrix4 result{};
    const float focal_length = 1.0F / std::tan(field_of_view_radians * 0.5F);
    result.values[0] = focal_length / aspect;
    result.values[5] = -focal_length;
    result.values[10] = far_plane / (near_plane - far_plane);
    result.values[11] = -1.0F;
    result.values[14] = far_plane * near_plane / (near_plane - far_plane);
    return result;
}

[[nodiscard]] Matrix4 model_matrix(const Cube3D& cube, float seconds) noexcept {
    constexpr float degrees_to_radians = 0.01745329251994329577F;
    const Vector3 angles{
        (cube.rotation_degrees.x + cube.spin_degrees_per_second.x * seconds) * degrees_to_radians,
        (cube.rotation_degrees.y + cube.spin_degrees_per_second.y * seconds) * degrees_to_radians,
        (cube.rotation_degrees.z + cube.spin_degrees_per_second.z * seconds) * degrees_to_radians};
    return multiply(translation(cube.position),
                    multiply(rotation_z(angles.z),
                             multiply(rotation_y(angles.y),
                                      multiply(rotation_x(angles.x), scaling(cube.scale)))));
}

#ifdef _WIN32

class GdiSession final {
public:
    GdiSession() {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&token_, &input, nullptr) != Gdiplus::Ok) {
            throw std::runtime_error{"GDI+ initialization failed"};
        }
    }

    ~GdiSession() noexcept {
        if (token_ != 0) {
            Gdiplus::GdiplusShutdown(token_);
        }
    }

    GdiSession(const GdiSession&) = delete;
    GdiSession& operator=(const GdiSession&) = delete;

private:
    ULONG_PTR token_{};
};

[[nodiscard]] std::wstring utf8_to_wide(std::string_view value) {
    if (value.empty()) {
        return {};
    }
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                          static_cast<int>(value.size()), nullptr, 0);
    if (count <= 0) {
        throw std::runtime_error{"Text contains invalid UTF-8"};
    }
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                            static_cast<int>(value.size()), result.data(), count) != count) {
        throw std::runtime_error{"UTF-8 to UTF-16 conversion failed"};
    }
    return result;
}

struct ResolvedFont {
    std::unique_ptr<Gdiplus::PrivateFontCollection> collection{};
    std::unique_ptr<Gdiplus::FontFamily> family{};
    INT style{Gdiplus::FontStyleRegular};
};

[[nodiscard]] ResolvedFont resolve_font(const FontResource& resource) {
    ResolvedFont result;
    if (!resource.source.empty()) {
        if (!std::filesystem::exists(resource.source)) {
            throw std::runtime_error{"Font source does not exist: " + resource.source.string()};
        }
        result.collection = std::make_unique<Gdiplus::PrivateFontCollection>();
        const std::wstring path = resource.source.wstring();
        if (result.collection->AddFontFile(path.c_str()) != Gdiplus::Ok) {
            throw std::runtime_error{"Unable to load font source: " + resource.source.string()};
        }
        result.family = std::make_unique<Gdiplus::FontFamily>();
        INT families_found = 0;
        if (result.collection->GetFamilies(1, result.family.get(), &families_found) != Gdiplus::Ok ||
            families_found == 0) {
            throw std::runtime_error{"Font source contains no usable family: " +
                                     resource.source.string()};
        }
    } else {
        const std::wstring family_name =
            utf8_to_wide(resource.family.empty() ? std::string_view{"Segoe UI"}
                                                 : std::string_view{resource.family});
        result.family = std::make_unique<Gdiplus::FontFamily>(family_name.c_str());
        if (result.family->GetLastStatus() != Gdiplus::Ok) {
            throw std::runtime_error{"System font family is unavailable: " + resource.family};
        }
    }
    if (resource.weight >= 600) {
        result.style |= Gdiplus::FontStyleBold;
    }
    if (resource.italic) {
        result.style |= Gdiplus::FontStyleItalic;
    }
    return result;
}

[[nodiscard]] std::size_t next_power_of_two(std::size_t value) noexcept {
    std::size_t result = 1;
    while (result < value) {
        result <<= 1U;
    }
    return result;
}

[[nodiscard]] TextAtlas rasterize_text_atlas(const Scene& scene) {
    GdiSession session;
    std::vector<ResolvedFont> fonts;
    fonts.reserve(scene.fonts.size() + 1);
    for (const auto& font : scene.fonts) {
        fonts.push_back(resolve_font(font));
    }
    const std::size_t default_font_index = fonts.size();
    fonts.push_back(resolve_font(FontResource{"", "Segoe UI", {}, 400, false}));

    struct MeasuredRun {
        std::wstring text{};
        std::size_t font_index{};
        float source_x{};
        float source_y{};
        std::uint32_t width{};
        std::uint32_t height{};
        std::uint32_t atlas_x{};
        std::uint32_t atlas_y{};
    };
    std::vector<MeasuredRun> measured;
    measured.reserve(scene.text_runs.size());

    Gdiplus::Bitmap measuring_bitmap{1, 1, PixelFormat32bppARGB};
    Gdiplus::Graphics measuring_graphics{&measuring_bitmap};
    Gdiplus::StringFormat format{Gdiplus::StringFormat::GenericTypographic()};
    format.SetFormatFlags(format.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces |
                          Gdiplus::StringFormatFlagsNoWrap);

    std::uint32_t maximum_width = 1;
    for (const auto& run : scene.text_runs) {
        std::size_t font_index = default_font_index;
        if (!run.font.empty()) {
            const auto found = std::ranges::find_if(
                scene.fonts, [&run](const FontResource& font) { return font.name == run.font; });
            if (found == scene.fonts.end()) {
                throw std::runtime_error{"Text references unknown font alias: " + run.font};
            }
            font_index = static_cast<std::size_t>(std::distance(scene.fonts.begin(), found));
        }
        const std::wstring text = utf8_to_wide(run.text);
        Gdiplus::Font font{fonts[font_index].family.get(), run.size, fonts[font_index].style,
                           Gdiplus::UnitPixel};
        if (font.GetLastStatus() != Gdiplus::Ok) {
            throw std::runtime_error{"Unable to construct requested font style"};
        }
        Gdiplus::RectF bounds;
        if (measuring_graphics.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font,
                                             Gdiplus::PointF{0.0F, 0.0F}, &format,
                                             &bounds) != Gdiplus::Ok) {
            throw std::runtime_error{"Unable to measure a text run"};
        }
        const auto width =
            static_cast<std::uint32_t>(std::max(1.0F, std::ceil(bounds.Width + 4.0F)));
        const auto height =
            static_cast<std::uint32_t>(std::max(1.0F, std::ceil(bounds.Height + 4.0F)));
        maximum_width = std::max(maximum_width, width + 4U);
        measured.push_back({text, font_index, bounds.X, bounds.Y, width, height, 0, 0});
    }

    const auto atlas_width = static_cast<std::uint32_t>(
        next_power_of_two(std::max<std::size_t>(512, std::min<std::size_t>(4096, maximum_width))));
    std::uint32_t cursor_x = 2;
    std::uint32_t cursor_y = 2;
    std::uint32_t row_height = 0;
    for (auto& run : measured) {
        if (run.width + 4U > atlas_width) {
            throw std::runtime_error{"A text run is too wide for the 4096-pixel font atlas"};
        }
        if (cursor_x + run.width + 2U > atlas_width) {
            cursor_x = 2;
            cursor_y += row_height + 2U;
            row_height = 0;
        }
        run.atlas_x = cursor_x;
        run.atlas_y = cursor_y;
        cursor_x += run.width + 2U;
        row_height = std::max(row_height, run.height);
    }
    const std::uint32_t required_height = cursor_y + row_height + 2U;
    if (required_height > 4096U) {
        throw std::runtime_error{"Text content exceeds the 4096-pixel font atlas height"};
    }
    const auto atlas_height = static_cast<std::uint32_t>(
        next_power_of_two(std::max<std::size_t>(64, required_height)));

    Gdiplus::Bitmap bitmap{static_cast<INT>(atlas_width), static_cast<INT>(atlas_height),
                           PixelFormat32bppARGB};
    if (bitmap.GetLastStatus() != Gdiplus::Ok) {
        throw std::runtime_error{"Unable to allocate the font atlas"};
    }
    Gdiplus::Graphics graphics{&bitmap};
    graphics.Clear(Gdiplus::Color{0, 0, 0, 0});
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    const Gdiplus::SolidBrush brush{Gdiplus::Color{255, 255, 255, 255}};
    for (std::size_t index = 0; index < measured.size(); ++index) {
        const auto& run = measured[index];
        const auto& source = scene.text_runs[index];
        Gdiplus::Font font{fonts[run.font_index].family.get(), source.size,
                           fonts[run.font_index].style, Gdiplus::UnitPixel};
        const Gdiplus::PointF origin{static_cast<float>(run.atlas_x) + 2.0F - run.source_x,
                                     static_cast<float>(run.atlas_y) + 2.0F - run.source_y};
        if (graphics.DrawString(run.text.c_str(), static_cast<INT>(run.text.size()), &font, origin,
                                &format, &brush) != Gdiplus::Ok) {
            throw std::runtime_error{"Unable to rasterize a text run"};
        }
    }

    Gdiplus::BitmapData data{};
    const Gdiplus::Rect lock_rect{0, 0, static_cast<INT>(atlas_width),
                                  static_cast<INT>(atlas_height)};
    if (bitmap.LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) !=
        Gdiplus::Ok) {
        throw std::runtime_error{"Unable to read the font atlas"};
    }

    TextAtlas atlas;
    atlas.width = atlas_width;
    atlas.height = atlas_height;
    atlas.pixels.resize(static_cast<std::size_t>(atlas_width) * atlas_height);
    const auto* first_row = static_cast<const std::uint8_t*>(data.Scan0);
    for (std::uint32_t y = 0; y < atlas_height; ++y) {
        const auto* row = first_row + static_cast<std::ptrdiff_t>(y) * data.Stride;
        for (std::uint32_t x = 0; x < atlas_width; ++x) {
            atlas.pixels[static_cast<std::size_t>(y) * atlas_width + x] = row[x * 4U + 3U];
        }
    }
    bitmap.UnlockBits(&data);
    atlas.pixels[0] = 255;
    atlas.placements.reserve(measured.size());
    for (const auto& run : measured) {
        atlas.placements.push_back(
            {static_cast<float>(run.width), static_cast<float>(run.height),
             static_cast<float>(run.atlas_x) / static_cast<float>(atlas_width),
             static_cast<float>(run.atlas_y) / static_cast<float>(atlas_height),
             static_cast<float>(run.atlas_x + run.width) / static_cast<float>(atlas_width),
             static_cast<float>(run.atlas_y + run.height) / static_cast<float>(atlas_height)});
    }
    return atlas;
}

#else

[[nodiscard]] TextAtlas rasterize_text_atlas(const Scene& scene) {
    TextAtlas atlas;
    atlas.placements.resize(scene.text_runs.size());
    return atlas;
}

#endif

#ifndef _WIN32
using Glyph = std::array<std::uint8_t, 7>;

[[nodiscard]] Glyph glyph(char input) noexcept {
    const char value = static_cast<char>(std::toupper(static_cast<unsigned char>(input)));
    switch (value) {
    case 'A': return {14, 17, 17, 31, 17, 17, 17};
    case 'B': return {30, 17, 17, 30, 17, 17, 30};
    case 'C': return {14, 17, 16, 16, 16, 17, 14};
    case 'D': return {30, 17, 17, 17, 17, 17, 30};
    case 'E': return {31, 16, 16, 30, 16, 16, 31};
    case 'F': return {31, 16, 16, 30, 16, 16, 16};
    case 'G': return {14, 17, 16, 23, 17, 17, 15};
    case 'H': return {17, 17, 17, 31, 17, 17, 17};
    case 'I': return {31, 4, 4, 4, 4, 4, 31};
    case 'J': return {7, 2, 2, 2, 18, 18, 12};
    case 'K': return {17, 18, 20, 24, 20, 18, 17};
    case 'L': return {16, 16, 16, 16, 16, 16, 31};
    case 'M': return {17, 27, 21, 21, 17, 17, 17};
    case 'N': return {17, 25, 21, 19, 17, 17, 17};
    case 'O': return {14, 17, 17, 17, 17, 17, 14};
    case 'P': return {30, 17, 17, 30, 16, 16, 16};
    case 'Q': return {14, 17, 17, 17, 21, 18, 13};
    case 'R': return {30, 17, 17, 30, 20, 18, 17};
    case 'S': return {15, 16, 16, 14, 1, 1, 30};
    case 'T': return {31, 4, 4, 4, 4, 4, 4};
    case 'U': return {17, 17, 17, 17, 17, 17, 14};
    case 'V': return {17, 17, 17, 17, 17, 10, 4};
    case 'W': return {17, 17, 17, 21, 21, 21, 10};
    case 'X': return {17, 17, 10, 4, 10, 17, 17};
    case 'Y': return {17, 17, 10, 4, 4, 4, 4};
    case 'Z': return {31, 1, 2, 4, 8, 16, 31};
    case '0': return {14, 17, 19, 21, 25, 17, 14};
    case '1': return {4, 12, 4, 4, 4, 4, 14};
    case '2': return {14, 17, 1, 2, 4, 8, 31};
    case '3': return {30, 1, 1, 14, 1, 1, 30};
    case '4': return {2, 6, 10, 18, 31, 2, 2};
    case '5': return {31, 16, 16, 30, 1, 1, 30};
    case '6': return {14, 16, 16, 30, 17, 17, 14};
    case '7': return {31, 1, 2, 4, 8, 8, 8};
    case '8': return {14, 17, 17, 14, 17, 17, 14};
    case '9': return {14, 17, 17, 15, 1, 1, 14};
    case '.': return {0, 0, 0, 0, 0, 12, 12};
    case ':': return {0, 12, 12, 0, 12, 12, 0};
    case '-': return {0, 0, 0, 31, 0, 0, 0};
    case '_': return {0, 0, 0, 0, 0, 0, 31};
    case '/': return {1, 2, 2, 4, 8, 8, 16};
    case '!': return {4, 4, 4, 4, 4, 0, 4};
    default: return {};
    }
}
#endif

void add_rectangle(std::vector<Vertex>& vertices, const Rectangle& rectangle, float width,
                   float height, float u0 = 0.0F, float v0 = 0.0F, float u1 = 0.0F,
                   float v1 = 0.0F) {
    const float left = rectangle.x / width * 2.0F - 1.0F;
    const float right = (rectangle.x + rectangle.width) / width * 2.0F - 1.0F;
    // Vulkan's positive-height viewport maps NDC -1 to the framebuffer's top edge.
    const float top = rectangle.y / height * 2.0F - 1.0F;
    const float bottom = (rectangle.y + rectangle.height) / height * 2.0F - 1.0F;
    const auto vertex = [&rectangle](float x, float y, float u, float v) {
        return Vertex{x, y, 0.0F, rectangle.color.red, rectangle.color.green, rectangle.color.blue,
                      rectangle.color.alpha, 0.0F, 0.0F, 1.0F, u, v};
    };
    vertices.insert(vertices.end(),
                    {vertex(left, top, u0, v0), vertex(right, top, u1, v0),
                     vertex(right, bottom, u1, v1), vertex(left, top, u0, v0),
                     vertex(right, bottom, u1, v1), vertex(left, bottom, u0, v1)});
}

void add_cube(Geometry& geometry, const Cube3D& cube) {
    const std::uint32_t first = static_cast<std::uint32_t>(geometry.vertices.size());
    const auto vertex = [&cube](float x, float y, float z, float nx, float ny, float nz) {
        return Vertex{x, y, z, cube.color.red, cube.color.green, cube.color.blue, cube.color.alpha,
                      nx, ny, nz, 0.0F, 0.0F};
    };
    const auto face = [&geometry, &vertex](Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 n) {
        geometry.vertices.insert(geometry.vertices.end(),
                                 {vertex(a.x, a.y, a.z, n.x, n.y, n.z),
                                  vertex(b.x, b.y, b.z, n.x, n.y, n.z),
                                  vertex(c.x, c.y, c.z, n.x, n.y, n.z),
                                  vertex(a.x, a.y, a.z, n.x, n.y, n.z),
                                  vertex(c.x, c.y, c.z, n.x, n.y, n.z),
                                  vertex(d.x, d.y, d.z, n.x, n.y, n.z)});
    };
    constexpr float low = -0.5F;
    constexpr float high = 0.5F;
    face({low, low, high}, {high, low, high}, {high, high, high}, {low, high, high}, {0, 0, 1});
    face({high, low, low}, {low, low, low}, {low, high, low}, {high, high, low}, {0, 0, -1});
    face({high, low, high}, {high, low, low}, {high, high, low}, {high, high, high}, {1, 0, 0});
    face({low, low, low}, {low, low, high}, {low, high, high}, {low, high, low}, {-1, 0, 0});
    face({low, high, high}, {high, high, high}, {high, high, low}, {low, high, low}, {0, 1, 0});
    face({low, low, low}, {high, low, low}, {high, low, high}, {low, low, high}, {0, -1, 0});
    geometry.meshes.push_back({first, 36, cube});
}

[[nodiscard]] Geometry build_geometry(const Scene& scene, const TextAtlas& atlas) {
    Geometry geometry;
    if (scene.scene_3d) {
        for (const auto& cube : scene.scene_3d->cubes) {
            add_cube(geometry, cube);
        }
    }
    geometry.ui_first_vertex = static_cast<std::uint32_t>(geometry.vertices.size());
    for (const auto& rectangle : scene.rectangles) {
        add_rectangle(geometry.vertices, rectangle, scene.width, scene.height);
    }
    for (std::size_t run_index = 0; run_index < scene.text_runs.size(); ++run_index) {
        const auto& run = scene.text_runs[run_index];
#ifdef _WIN32
        const auto& placement = atlas.placements.at(run_index);
        add_rectangle(geometry.vertices,
                      Rectangle{run.x, run.y, placement.width, placement.height, run.color},
                      scene.width, scene.height, placement.u0, placement.v0, placement.u1,
                      placement.v1);
#else
        const float pixel = run.size / 7.0F;
        float cursor_x = run.x;
        float cursor_y = run.y;
        for (const char character : run.text) {
            if (character == '\n') {
                cursor_x = run.x;
                cursor_y += pixel * 9.0F;
                continue;
            }
            const auto bitmap = glyph(character);
            for (std::size_t row = 0; row < bitmap.size(); ++row) {
                for (std::size_t column = 0; column < 5; ++column) {
                    const auto mask = static_cast<std::uint8_t>(1U << (4U - column));
                    if ((bitmap[row] & mask) == 0U) {
                        continue;
                    }
                    add_rectangle(geometry.vertices,
                                  Rectangle{cursor_x + static_cast<float>(column) * pixel,
                                            cursor_y + static_cast<float>(row) * pixel, pixel,
                                            pixel, run.color},
                                  scene.width, scene.height);
                }
            }
            cursor_x += pixel * 6.0F;
        }
#endif
    }
    geometry.ui_vertex_count =
        static_cast<std::uint32_t>(geometry.vertices.size()) - geometry.ui_first_vertex;
    return geometry;
}

[[nodiscard]] std::vector<std::uint32_t> read_spirv(const std::filesystem::path& path) {
    std::ifstream stream{path, std::ios::binary | std::ios::ate};
    if (!stream) {
        throw std::runtime_error{"Unable to open SPIR-V shader: " + path.string()};
    }
    const auto size = stream.tellg();
    if (size <= 0 || size % static_cast<std::streamoff>(sizeof(std::uint32_t)) != 0) {
        throw std::runtime_error{"Invalid SPIR-V shader size: " + path.string()};
    }
    std::vector<std::uint32_t> words(static_cast<std::size_t>(size) / sizeof(std::uint32_t));
    stream.seekg(0);
    stream.read(reinterpret_cast<char*>(words.data()), size);
    if (!stream) {
        throw std::runtime_error{"Unable to read SPIR-V shader: " + path.string()};
    }
    return words;
}

class BrowserRuntime final {
public:
    BrowserRuntime() = default;
    ~BrowserRuntime() noexcept { reset(); }
    BrowserRuntime(const BrowserRuntime&) = delete;
    BrowserRuntime& operator=(const BrowserRuntime&) = delete;

    void initialize(const Scene& scene, const std::string& title, const BrowserOptions& options) {
        if (scene.width <= 0.0F || scene.height <= 0.0F) {
            throw std::invalid_argument{"Scene dimensions must be positive"};
        }
        scene_ = scene;
        options_ = options;
        shader_directory_ = options.shader_directory;
        if (glfwInit() != GLFW_TRUE) {
            throw std::runtime_error{"glfwInit failed"};
        }
        glfw_initialized_ = true;
        if (glfwVulkanSupported() != GLFW_TRUE) {
            throw std::runtime_error{"GLFW reports that Vulkan is unavailable"};
        }

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
        glfwWindowHint(GLFW_VISIBLE, options.visible ? GLFW_TRUE : GLFW_FALSE);
        window_ = glfwCreateWindow(static_cast<int>(scene.width), static_cast<int>(scene.height),
                                   title.c_str(), nullptr, nullptr);
        if (window_ == nullptr) {
            throw std::runtime_error{"glfwCreateWindow failed"};
        }
        glfwSetWindowUserPointer(window_, this);
        glfwSetCursorPosCallback(window_, [](GLFWwindow* window, double x, double y) {
            auto* runtime = static_cast<BrowserRuntime*>(glfwGetWindowUserPointer(window));
            runtime->guard_input([runtime, x, y] { runtime->cursor_moved(x, y); });
        });
        glfwSetMouseButtonCallback(window_, [](GLFWwindow* window, int button, int action, int) {
            auto* runtime = static_cast<BrowserRuntime*>(glfwGetWindowUserPointer(window));
            runtime->guard_input(
                [runtime, button, action] { runtime->mouse_button(button, action); });
        });

        std::uint32_t extension_count = 0;
        const char** extensions = glfwGetRequiredInstanceExtensions(&extension_count);
        if (extensions == nullptr || extension_count == 0) {
            throw std::runtime_error{"GLFW returned no Vulkan surface extensions"};
        }

        RendererConfig config;
        config.application_name = title;
        config.required_instance_extensions.reserve(extension_count);
        for (std::uint32_t index = 0; index < extension_count; ++index) {
            config.required_instance_extensions.emplace_back(extensions[index]);
        }
        config.required_device_extensions.emplace_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        config.surface_factory = [this](VkInstance instance) {
            VkSurfaceKHR surface = VK_NULL_HANDLE;
            check(glfwCreateWindowSurface(instance, window_, nullptr, &surface),
                  "glfwCreateWindowSurface");
            return surface;
        };
        context_.emplace(VulkanRenderer::create(config));

        text_atlas_ = rasterize_text_atlas(scene);
        geometry_ = build_geometry(scene, text_atlas_);
        scene_3d_ = scene.scene_3d;
        clear_color_ = scene.clear_color;
        create_swapchain(scene);
        if (scene_3d_) {
            constexpr float degrees_to_radians = 0.01745329251994329577F;
            const Matrix4 projection = perspective(
                scene_3d_->field_of_view_degrees * degrees_to_radians,
                static_cast<float>(extent_.width) / static_cast<float>(extent_.height), 0.1F,
                100.0F);
            view_projection_ = multiply(projection,
                                        look_at(scene_3d_->camera, scene_3d_->target));
        }
        depth_format_ = find_depth_format();
        create_render_pass();
        create_depth_resources();
        create_text_resources();
        create_pipelines(options.shader_directory);
        create_framebuffers();
        create_vertex_buffer(geometry_.vertices);
        create_commands();
        create_synchronization();
        start_time_ = std::chrono::steady_clock::now();
    }

    void event_loop(std::size_t frame_limit) {
        std::size_t frames = 0;
        while (glfwWindowShouldClose(window_) == GLFW_FALSE &&
               (frame_limit == 0 || frames < frame_limit)) {
            glfwPollEvents();
            draw_frame();
            ++frames;
        }
        check(vkDeviceWaitIdle(context_->device()), "vkDeviceWaitIdle");
        if (input_error_) std::rethrow_exception(input_error_);
    }

private:
    template <typename Callback>
    void guard_input(Callback&& callback) noexcept {
        try {
            callback();
        } catch (...) {
            input_error_ = std::current_exception();
            glfwSetWindowShouldClose(window_, GLFW_TRUE);
        }
    }

    [[nodiscard]] std::optional<std::size_t> hit_test(double x, double y) const noexcept {
        for (std::size_t index = scene_.buttons.size(); index > 0; --index) {
            const auto& bounds = scene_.buttons[index - 1].bounds;
            if (x >= bounds.x && y >= bounds.y && x < bounds.x + bounds.width &&
                y < bounds.y + bounds.height) {
                return index - 1;
            }
        }
        return std::nullopt;
    }

    void cursor_moved(double x, double y) {
        cursor_x_ = x;
        cursor_y_ = y;
        const auto next = hit_test(x, y);
        if (next == hovered_button_) return;
        hovered_button_ = next;
        rebuild_geometry();
    }

    void mouse_button(int button, int action) {
        if (button != GLFW_MOUSE_BUTTON_LEFT) return;
        if (action == GLFW_PRESS) {
            pressed_button_ = hovered_button_;
            rebuild_geometry();
            return;
        }
        if (action != GLFW_RELEASE) return;

        const bool activated = pressed_button_ && hovered_button_ == pressed_button_;
        const std::string action_name =
            activated ? scene_.buttons[*pressed_button_].action : std::string{};
        pressed_button_.reset();
        if (activated && options_.action_handler) {
            options_.action_handler(action_name);
            if (options_.scene_provider) {
                replace_scene(options_.scene_provider());
                return;
            }
        }
        rebuild_geometry();
    }

    void apply_button_colors() {
        for (std::size_t index = 0; index < scene_.buttons.size(); ++index) {
            const auto& button = scene_.buttons[index];
            if (button.rectangle_index >= scene_.rectangles.size()) continue;
            Color color = button.normal_color;
            if (hovered_button_ == index) color = button.hover_color;
            if (pressed_button_ == index) color = button.pressed_color;
            scene_.rectangles[button.rectangle_index].color = color;
        }
    }

    void destroy_vertex_buffer() noexcept {
        if (vertex_buffer_ != VK_NULL_HANDLE) {
            vkDestroyBuffer(context_->device(), vertex_buffer_, nullptr);
            vertex_buffer_ = VK_NULL_HANDLE;
        }
        if (vertex_memory_ != VK_NULL_HANDLE) {
            vkFreeMemory(context_->device(), vertex_memory_, nullptr);
            vertex_memory_ = VK_NULL_HANDLE;
        }
    }

    void destroy_dynamic_resources() noexcept {
        destroy_vertex_buffer();
        if (scene_pipeline_ != VK_NULL_HANDLE) {
            vkDestroyPipeline(context_->device(), scene_pipeline_, nullptr);
            scene_pipeline_ = VK_NULL_HANDLE;
        }
        if (ui_pipeline_ != VK_NULL_HANDLE) {
            vkDestroyPipeline(context_->device(), ui_pipeline_, nullptr);
            ui_pipeline_ = VK_NULL_HANDLE;
        }
        if (scene_pipeline_layout_ != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(context_->device(), scene_pipeline_layout_, nullptr);
            scene_pipeline_layout_ = VK_NULL_HANDLE;
        }
        if (ui_pipeline_layout_ != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(context_->device(), ui_pipeline_layout_, nullptr);
            ui_pipeline_layout_ = VK_NULL_HANDLE;
        }
        if (text_descriptor_pool_ != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(context_->device(), text_descriptor_pool_, nullptr);
            text_descriptor_pool_ = VK_NULL_HANDLE;
            text_descriptor_set_ = VK_NULL_HANDLE;
        }
        if (text_descriptor_layout_ != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(context_->device(), text_descriptor_layout_, nullptr);
            text_descriptor_layout_ = VK_NULL_HANDLE;
        }
        if (text_sampler_ != VK_NULL_HANDLE) {
            vkDestroySampler(context_->device(), text_sampler_, nullptr);
            text_sampler_ = VK_NULL_HANDLE;
        }
        if (text_image_view_ != VK_NULL_HANDLE) {
            vkDestroyImageView(context_->device(), text_image_view_, nullptr);
            text_image_view_ = VK_NULL_HANDLE;
        }
        if (text_image_ != VK_NULL_HANDLE) {
            vkDestroyImage(context_->device(), text_image_, nullptr);
            text_image_ = VK_NULL_HANDLE;
        }
        if (text_memory_ != VK_NULL_HANDLE) {
            vkFreeMemory(context_->device(), text_memory_, nullptr);
            text_memory_ = VK_NULL_HANDLE;
        }
    }

    void rebuild_geometry() {
        check(vkDeviceWaitIdle(context_->device()), "vkDeviceWaitIdle");
        apply_button_colors();
        geometry_ = build_geometry(scene_, text_atlas_);
        destroy_vertex_buffer();
        create_vertex_buffer(geometry_.vertices);
    }

    void replace_scene(Scene scene) {
        if (scene.width != scene_.width || scene.height != scene_.height) {
            throw std::runtime_error{"Reactive updates may not change viewport dimensions"};
        }
        check(vkDeviceWaitIdle(context_->device()), "vkDeviceWaitIdle");
        scene_ = std::move(scene);
        hovered_button_ = hit_test(cursor_x_, cursor_y_);
        pressed_button_.reset();
        apply_button_colors();
        text_atlas_ = rasterize_text_atlas(scene_);
        geometry_ = build_geometry(scene_, text_atlas_);
        scene_3d_ = scene_.scene_3d;
        clear_color_ = scene_.clear_color;
        destroy_dynamic_resources();
        create_text_resources();
        create_pipelines(shader_directory_);
        create_vertex_buffer(geometry_.vertices);
    }

    void create_swapchain(const Scene& scene) {
        VkSurfaceCapabilitiesKHR capabilities{};
        check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(context_->physical_device(),
                                                        context_->surface(), &capabilities),
              "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

        std::uint32_t format_count = 0;
        check(vkGetPhysicalDeviceSurfaceFormatsKHR(context_->physical_device(), context_->surface(),
                                                   &format_count, nullptr),
              "vkGetPhysicalDeviceSurfaceFormatsKHR");
        std::vector<VkSurfaceFormatKHR> formats(format_count);
        check(vkGetPhysicalDeviceSurfaceFormatsKHR(context_->physical_device(), context_->surface(),
                                                   &format_count, formats.data()),
              "vkGetPhysicalDeviceSurfaceFormatsKHR");
        if (formats.empty()) {
            throw std::runtime_error{"The Vulkan surface exposes no image formats"};
        }
        surface_format_ = formats.front();
        for (const auto& candidate : formats) {
            if (candidate.format == VK_FORMAT_B8G8R8A8_SRGB &&
                candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                surface_format_ = candidate;
                break;
            }
        }

        if (capabilities.currentExtent.width != std::numeric_limits<std::uint32_t>::max()) {
            extent_ = capabilities.currentExtent;
        } else {
            extent_.width = std::clamp(static_cast<std::uint32_t>(scene.width),
                                      capabilities.minImageExtent.width,
                                      capabilities.maxImageExtent.width);
            extent_.height = std::clamp(static_cast<std::uint32_t>(scene.height),
                                       capabilities.minImageExtent.height,
                                       capabilities.maxImageExtent.height);
        }

        std::uint32_t image_count = capabilities.minImageCount + 1;
        if (capabilities.maxImageCount != 0) {
            image_count = std::min(image_count, capabilities.maxImageCount);
        }
        const std::array queue_families{context_->graphics_queue_family(),
                                        context_->present_queue_family()};
        const bool separate_queues = queue_families[0] != queue_families[1];
        VkCompositeAlphaFlagBitsKHR composite_alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        if ((capabilities.supportedCompositeAlpha &
             static_cast<VkCompositeAlphaFlagsKHR>(composite_alpha)) == 0U) {
            constexpr std::array choices{VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                                         VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
                                         VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR};
            for (const auto choice : choices) {
                if ((capabilities.supportedCompositeAlpha &
                     static_cast<VkCompositeAlphaFlagsKHR>(choice)) != 0U) {
                    composite_alpha = choice;
                    break;
                }
            }
        }
        const VkSwapchainCreateInfoKHR create_info{
            .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
            .pNext = nullptr,
            .flags = 0,
            .surface = context_->surface(),
            .minImageCount = image_count,
            .imageFormat = surface_format_.format,
            .imageColorSpace = surface_format_.colorSpace,
            .imageExtent = extent_,
            .imageArrayLayers = 1,
            .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            .imageSharingMode = separate_queues ? VK_SHARING_MODE_CONCURRENT
                                                : VK_SHARING_MODE_EXCLUSIVE,
            .queueFamilyIndexCount = separate_queues ? 2U : 0U,
            .pQueueFamilyIndices = separate_queues ? queue_families.data() : nullptr,
            .preTransform = capabilities.currentTransform,
            .compositeAlpha = composite_alpha,
            .presentMode = VK_PRESENT_MODE_FIFO_KHR,
            .clipped = VK_TRUE,
            .oldSwapchain = VK_NULL_HANDLE,
        };
        check(vkCreateSwapchainKHR(context_->device(), &create_info, nullptr, &swapchain_),
              "vkCreateSwapchainKHR");

        check(vkGetSwapchainImagesKHR(context_->device(), swapchain_, &image_count, nullptr),
              "vkGetSwapchainImagesKHR");
        images_.resize(image_count);
        check(vkGetSwapchainImagesKHR(context_->device(), swapchain_, &image_count, images_.data()),
              "vkGetSwapchainImagesKHR");
        image_views_.reserve(images_.size());
        for (const auto image : images_) {
            const VkImageViewCreateInfo view_info{
                .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .image = image,
                .viewType = VK_IMAGE_VIEW_TYPE_2D,
                .format = surface_format_.format,
                .components = {},
                .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
            };
            VkImageView view = VK_NULL_HANDLE;
            check(vkCreateImageView(context_->device(), &view_info, nullptr, &view),
                  "vkCreateImageView");
            image_views_.push_back(view);
        }
    }

    void create_render_pass() {
        const std::array attachments{
            VkAttachmentDescription{0, surface_format_.format, VK_SAMPLE_COUNT_1_BIT,
                                    VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE,
                                    VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                    VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED,
                                    VK_IMAGE_LAYOUT_PRESENT_SRC_KHR},
            VkAttachmentDescription{0, depth_format_, VK_SAMPLE_COUNT_1_BIT,
                                    VK_ATTACHMENT_LOAD_OP_CLEAR,
                                    VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                    VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                    VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED,
                                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
        };
        const VkAttachmentReference color_reference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        const VkAttachmentReference depth_reference{1,
                                                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        const VkSubpassDescription subpass{
            .flags = 0,
            .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
            .inputAttachmentCount = 0,
            .pInputAttachments = nullptr,
            .colorAttachmentCount = 1,
            .pColorAttachments = &color_reference,
            .pResolveAttachments = nullptr,
            .pDepthStencilAttachment = &depth_reference,
            .preserveAttachmentCount = 0,
            .pPreserveAttachments = nullptr,
        };
        const VkSubpassDependency dependency{
            .srcSubpass = VK_SUBPASS_EXTERNAL,
            .dstSubpass = 0,
            .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
            .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
            .srcAccessMask = 0,
            .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                             VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            .dependencyFlags = 0,
        };
        const VkRenderPassCreateInfo create_info{
            .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .attachmentCount = static_cast<std::uint32_t>(attachments.size()),
            .pAttachments = attachments.data(),
            .subpassCount = 1,
            .pSubpasses = &subpass,
            .dependencyCount = 1,
            .pDependencies = &dependency,
        };
        check(vkCreateRenderPass(context_->device(), &create_info, nullptr, &render_pass_),
              "vkCreateRenderPass");
    }

    [[nodiscard]] VkFormat find_depth_format() const {
        constexpr std::array candidates{VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT,
                                        VK_FORMAT_D24_UNORM_S8_UINT};
        for (const auto format : candidates) {
            VkFormatProperties properties{};
            vkGetPhysicalDeviceFormatProperties(context_->physical_device(), format, &properties);
            if ((properties.optimalTilingFeatures &
                 VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0U) {
                return format;
            }
        }
        throw std::runtime_error{"No supported Vulkan depth format is available"};
    }

    void create_depth_resources() {
        depth_images_.resize(images_.size(), VK_NULL_HANDLE);
        depth_memories_.resize(images_.size(), VK_NULL_HANDLE);
        depth_views_.resize(images_.size(), VK_NULL_HANDLE);
        for (std::size_t index = 0; index < images_.size(); ++index) {
            const VkImageCreateInfo image_info{
                VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                nullptr,
                0,
                VK_IMAGE_TYPE_2D,
                depth_format_,
                {extent_.width, extent_.height, 1},
                1,
                1,
                VK_SAMPLE_COUNT_1_BIT,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_SHARING_MODE_EXCLUSIVE,
                0,
                nullptr,
                VK_IMAGE_LAYOUT_UNDEFINED};
            check(vkCreateImage(context_->device(), &image_info, nullptr, &depth_images_[index]),
                  "vkCreateImage");
            VkMemoryRequirements requirements{};
            vkGetImageMemoryRequirements(context_->device(), depth_images_[index], &requirements);
            const VkMemoryAllocateInfo allocation_info{
                VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, requirements.size,
                memory_type(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
            check(vkAllocateMemory(context_->device(), &allocation_info, nullptr,
                                   &depth_memories_[index]),
                  "vkAllocateMemory");
            check(vkBindImageMemory(context_->device(), depth_images_[index],
                                    depth_memories_[index], 0),
                  "vkBindImageMemory");
            const VkImageViewCreateInfo view_info{
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                nullptr,
                0,
                depth_images_[index],
                VK_IMAGE_VIEW_TYPE_2D,
                depth_format_,
                {},
                {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}};
            check(vkCreateImageView(context_->device(), &view_info, nullptr, &depth_views_[index]),
                  "vkCreateImageView");
        }
    }

    void create_text_resources() {
        const VkDeviceSize atlas_size = static_cast<VkDeviceSize>(text_atlas_.pixels.size());
        VkBuffer staging_buffer = VK_NULL_HANDLE;
        VkDeviceMemory staging_memory = VK_NULL_HANDLE;
        VkCommandPool transfer_pool = VK_NULL_HANDLE;
        try {
            const VkBufferCreateInfo staging_info{
                VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, atlas_size,
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
            check(vkCreateBuffer(context_->device(), &staging_info, nullptr, &staging_buffer),
                  "vkCreateBuffer");
            VkMemoryRequirements staging_requirements{};
            vkGetBufferMemoryRequirements(context_->device(), staging_buffer,
                                          &staging_requirements);
            const VkMemoryAllocateInfo staging_allocation{
                VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, staging_requirements.size,
                memory_type(staging_requirements.memoryTypeBits,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
            check(vkAllocateMemory(context_->device(), &staging_allocation, nullptr,
                                   &staging_memory),
                  "vkAllocateMemory");
            check(vkBindBufferMemory(context_->device(), staging_buffer, staging_memory, 0),
                  "vkBindBufferMemory");
            void* mapped = nullptr;
            check(vkMapMemory(context_->device(), staging_memory, 0, atlas_size, 0, &mapped),
                  "vkMapMemory");
            std::memcpy(mapped, text_atlas_.pixels.data(), text_atlas_.pixels.size());
            vkUnmapMemory(context_->device(), staging_memory);

            const VkImageCreateInfo image_info{
                VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                nullptr,
                0,
                VK_IMAGE_TYPE_2D,
                VK_FORMAT_R8_UNORM,
                {text_atlas_.width, text_atlas_.height, 1},
                1,
                1,
                VK_SAMPLE_COUNT_1_BIT,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_SHARING_MODE_EXCLUSIVE,
                0,
                nullptr,
                VK_IMAGE_LAYOUT_UNDEFINED};
            check(vkCreateImage(context_->device(), &image_info, nullptr, &text_image_),
                  "vkCreateImage");
            VkMemoryRequirements image_requirements{};
            vkGetImageMemoryRequirements(context_->device(), text_image_, &image_requirements);
            const VkMemoryAllocateInfo image_allocation{
                VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, image_requirements.size,
                memory_type(image_requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
            check(vkAllocateMemory(context_->device(), &image_allocation, nullptr, &text_memory_),
                  "vkAllocateMemory");
            check(vkBindImageMemory(context_->device(), text_image_, text_memory_, 0),
                  "vkBindImageMemory");

            const VkCommandPoolCreateInfo pool_info{
                VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, context_->graphics_queue_family()};
            check(vkCreateCommandPool(context_->device(), &pool_info, nullptr, &transfer_pool),
                  "vkCreateCommandPool");
            VkCommandBuffer command = VK_NULL_HANDLE;
            const VkCommandBufferAllocateInfo command_allocation{
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, transfer_pool,
                VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
            check(vkAllocateCommandBuffers(context_->device(), &command_allocation, &command),
                  "vkAllocateCommandBuffers");
            const VkCommandBufferBeginInfo begin_info{
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
            check(vkBeginCommandBuffer(command, &begin_info), "vkBeginCommandBuffer");
            const VkImageMemoryBarrier to_transfer{
                VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                nullptr,
                0,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_QUEUE_FAMILY_IGNORED,
                VK_QUEUE_FAMILY_IGNORED,
                text_image_,
                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                                 &to_transfer);
            const VkBufferImageCopy copy_region{
                0,
                0,
                0,
                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                {0, 0, 0},
                {text_atlas_.width, text_atlas_.height, 1}};
            vkCmdCopyBufferToImage(command, staging_buffer, text_image_,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy_region);
            const VkImageMemoryBarrier to_shader{
                VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                nullptr,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_QUEUE_FAMILY_IGNORED,
                VK_QUEUE_FAMILY_IGNORED,
                text_image_,
                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                                 1, &to_shader);
            check(vkEndCommandBuffer(command), "vkEndCommandBuffer");
            const VkSubmitInfo submit_info{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr,
                                           nullptr, 1, &command, 0, nullptr};
            check(vkQueueSubmit(context_->graphics_queue(), 1, &submit_info, VK_NULL_HANDLE),
                  "vkQueueSubmit");
            check(vkQueueWaitIdle(context_->graphics_queue()), "vkQueueWaitIdle");
            vkDestroyCommandPool(context_->device(), transfer_pool, nullptr);
            transfer_pool = VK_NULL_HANDLE;
            vkDestroyBuffer(context_->device(), staging_buffer, nullptr);
            staging_buffer = VK_NULL_HANDLE;
            vkFreeMemory(context_->device(), staging_memory, nullptr);
            staging_memory = VK_NULL_HANDLE;

            const VkImageViewCreateInfo view_info{
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                nullptr,
                0,
                text_image_,
                VK_IMAGE_VIEW_TYPE_2D,
                VK_FORMAT_R8_UNORM,
                {},
                {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            check(vkCreateImageView(context_->device(), &view_info, nullptr, &text_image_view_),
                  "vkCreateImageView");
            const VkSamplerCreateInfo sampler_info{
                VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                nullptr,
                0,
                VK_FILTER_LINEAR,
                VK_FILTER_LINEAR,
                VK_SAMPLER_MIPMAP_MODE_LINEAR,
                VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                0.0F,
                VK_FALSE,
                1.0F,
                VK_FALSE,
                VK_COMPARE_OP_ALWAYS,
                0.0F,
                0.0F,
                VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
                VK_FALSE};
            check(vkCreateSampler(context_->device(), &sampler_info, nullptr, &text_sampler_),
                  "vkCreateSampler");

            const VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                                       1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
            const VkDescriptorSetLayoutCreateInfo layout_info{
                VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 1, &binding};
            check(vkCreateDescriptorSetLayout(context_->device(), &layout_info, nullptr,
                                              &text_descriptor_layout_),
                  "vkCreateDescriptorSetLayout");
            const VkDescriptorPoolSize pool_size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
            const VkDescriptorPoolCreateInfo pool_create_info{
                VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 1, 1, &pool_size};
            check(vkCreateDescriptorPool(context_->device(), &pool_create_info, nullptr,
                                         &text_descriptor_pool_),
                  "vkCreateDescriptorPool");
            const VkDescriptorSetAllocateInfo set_allocation{
                VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, text_descriptor_pool_, 1,
                &text_descriptor_layout_};
            check(vkAllocateDescriptorSets(context_->device(), &set_allocation,
                                           &text_descriptor_set_),
                  "vkAllocateDescriptorSets");
            const VkDescriptorImageInfo image_descriptor{
                text_sampler_, text_image_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                             nullptr,
                                             text_descriptor_set_,
                                             0,
                                             0,
                                             1,
                                             VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                             &image_descriptor,
                                             nullptr,
                                             nullptr};
            vkUpdateDescriptorSets(context_->device(), 1, &write, 0, nullptr);
        } catch (...) {
            if (transfer_pool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(context_->device(), transfer_pool, nullptr);
            }
            if (staging_buffer != VK_NULL_HANDLE) {
                vkDestroyBuffer(context_->device(), staging_buffer, nullptr);
            }
            if (staging_memory != VK_NULL_HANDLE) {
                vkFreeMemory(context_->device(), staging_memory, nullptr);
            }
            throw;
        }
    }

    [[nodiscard]] VkShaderModule shader_module(const std::filesystem::path& path) const {
        const auto code = read_spirv(path);
        const VkShaderModuleCreateInfo create_info{
            .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .codeSize = code.size() * sizeof(std::uint32_t),
            .pCode = code.data(),
        };
        VkShaderModule module = VK_NULL_HANDLE;
        check(vkCreateShaderModule(context_->device(), &create_info, nullptr, &module),
              "vkCreateShaderModule");
        return module;
    }

    [[nodiscard]] VkPipeline create_graphics_pipeline(
        const std::filesystem::path& vertex_path, const std::filesystem::path& fragment_path,
        VkPipelineLayout layout, bool depth_test, bool cull_back_faces) {
        VkShaderModule vertex_shader = VK_NULL_HANDLE;
        VkShaderModule fragment_shader = VK_NULL_HANDLE;
        try {
            vertex_shader = shader_module(vertex_path);
            fragment_shader = shader_module(fragment_path);
            const std::array stages{
                VkPipelineShaderStageCreateInfo{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT,
                                                vertex_shader, "main", nullptr},
                VkPipelineShaderStageCreateInfo{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT,
                                                fragment_shader, "main", nullptr},
            };
            const VkVertexInputBindingDescription binding{0, sizeof(Vertex),
                                                          VK_VERTEX_INPUT_RATE_VERTEX};
            const std::array attributes{
                VkVertexInputAttributeDescription{0, 0, VK_FORMAT_R32G32B32_SFLOAT,
                                                  offsetof(Vertex, x)},
                VkVertexInputAttributeDescription{1, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
                                                  offsetof(Vertex, red)},
                VkVertexInputAttributeDescription{2, 0, VK_FORMAT_R32G32B32_SFLOAT,
                                                  offsetof(Vertex, normal_x)},
                VkVertexInputAttributeDescription{3, 0, VK_FORMAT_R32G32_SFLOAT,
                                                  offsetof(Vertex, texture_u)},
            };
            const VkPipelineVertexInputStateCreateInfo vertex_input{
                VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &binding,
                static_cast<std::uint32_t>(attributes.size()), attributes.data()};
            const VkPipelineInputAssemblyStateCreateInfo assembly{
                VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0,
                VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
            const VkViewport viewport{0.0F, 0.0F, static_cast<float>(extent_.width),
                                      static_cast<float>(extent_.height), 0.0F, 1.0F};
            const VkRect2D scissor{{0, 0}, extent_};
            const VkPipelineViewportStateCreateInfo viewport_state{
                VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, &viewport, 1,
                &scissor};
            const VkPipelineRasterizationStateCreateInfo rasterization{
                VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
                nullptr,
                0,
                VK_FALSE,
                VK_FALSE,
                VK_POLYGON_MODE_FILL,
                cull_back_faces ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE,
                VK_FRONT_FACE_CLOCKWISE,
                VK_FALSE,
                0.0F,
                0.0F,
                0.0F,
                1.0F};
            const VkPipelineMultisampleStateCreateInfo multisampling{
                VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0,
                VK_SAMPLE_COUNT_1_BIT, VK_FALSE, 1.0F, nullptr, VK_FALSE, VK_FALSE};
            const VkPipelineDepthStencilStateCreateInfo depth_stencil{
                VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
                nullptr,
                0,
                depth_test ? VK_TRUE : VK_FALSE,
                depth_test ? VK_TRUE : VK_FALSE,
                VK_COMPARE_OP_LESS,
                VK_FALSE,
                VK_FALSE,
                {},
                {},
                0.0F,
                1.0F};
            const VkPipelineColorBlendAttachmentState blend_attachment{
                VK_TRUE,
                VK_BLEND_FACTOR_SRC_ALPHA,
                VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                VK_BLEND_OP_ADD,
                VK_BLEND_FACTOR_ONE,
                VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                VK_BLEND_OP_ADD,
                VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                    VK_COLOR_COMPONENT_A_BIT};
            const VkPipelineColorBlendStateCreateInfo blending{
                VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE,
                VK_LOGIC_OP_COPY, 1, &blend_attachment, {0.0F, 0.0F, 0.0F, 0.0F}};
            const VkGraphicsPipelineCreateInfo pipeline_info{
                VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                nullptr,
                0,
                static_cast<std::uint32_t>(stages.size()),
                stages.data(),
                &vertex_input,
                &assembly,
                nullptr,
                &viewport_state,
                &rasterization,
                &multisampling,
                &depth_stencil,
                &blending,
                nullptr,
                layout,
                render_pass_,
                0,
                VK_NULL_HANDLE,
                -1};
            VkPipeline pipeline = VK_NULL_HANDLE;
            check(vkCreateGraphicsPipelines(context_->device(), VK_NULL_HANDLE, 1, &pipeline_info,
                                            nullptr, &pipeline),
                  "vkCreateGraphicsPipelines");
            vkDestroyShaderModule(context_->device(), fragment_shader, nullptr);
            vkDestroyShaderModule(context_->device(), vertex_shader, nullptr);
            return pipeline;
        } catch (...) {
            if (fragment_shader != VK_NULL_HANDLE) {
                vkDestroyShaderModule(context_->device(), fragment_shader, nullptr);
            }
            if (vertex_shader != VK_NULL_HANDLE) {
                vkDestroyShaderModule(context_->device(), vertex_shader, nullptr);
            }
            throw;
        }
    }

    void create_pipelines(const std::filesystem::path& shader_directory) {
        const VkPipelineLayoutCreateInfo ui_layout_info{
            VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1,
            &text_descriptor_layout_, 0, nullptr};
        check(vkCreatePipelineLayout(context_->device(), &ui_layout_info, nullptr,
                                     &ui_pipeline_layout_),
              "vkCreatePipelineLayout");

        const VkPushConstantRange push_range{VK_SHADER_STAGE_VERTEX_BIT, 0,
                                             static_cast<std::uint32_t>(sizeof(PushConstants))};
        const VkPipelineLayoutCreateInfo scene_layout_info{
            VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 0, nullptr, 1, &push_range};
        check(vkCreatePipelineLayout(context_->device(), &scene_layout_info, nullptr,
                                     &scene_pipeline_layout_),
              "vkCreatePipelineLayout");

        ui_pipeline_ = create_graphics_pipeline(shader_directory / "ui.vert.spv",
                                                shader_directory / "ui.frag.spv",
                                                ui_pipeline_layout_, false, false);
        scene_pipeline_ = create_graphics_pipeline(shader_directory / "scene3d.vert.spv",
                                                   shader_directory / "scene3d.frag.spv",
                                                   scene_pipeline_layout_, true, true);
    }

    void create_framebuffers() {
        framebuffers_.reserve(image_views_.size());
        for (std::size_t index = 0; index < image_views_.size(); ++index) {
            const std::array attachments{image_views_[index], depth_views_[index]};
            const VkFramebufferCreateInfo create_info{
                VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, render_pass_,
                static_cast<std::uint32_t>(attachments.size()), attachments.data(), extent_.width,
                extent_.height, 1};
            VkFramebuffer framebuffer = VK_NULL_HANDLE;
            check(vkCreateFramebuffer(context_->device(), &create_info, nullptr, &framebuffer),
                  "vkCreateFramebuffer");
            framebuffers_.push_back(framebuffer);
        }
    }

    [[nodiscard]] std::uint32_t memory_type(std::uint32_t allowed,
                                            VkMemoryPropertyFlags required) const {
        VkPhysicalDeviceMemoryProperties properties{};
        vkGetPhysicalDeviceMemoryProperties(context_->physical_device(), &properties);
        for (std::uint32_t index = 0; index < properties.memoryTypeCount; ++index) {
            if ((allowed & (1U << index)) != 0U &&
                (properties.memoryTypes[index].propertyFlags & required) == required) {
                return index;
            }
        }
        throw std::runtime_error{"No compatible Vulkan memory type is available"};
    }

    void create_vertex_buffer(const std::vector<Vertex>& vertices) {
        const VkDeviceSize size = std::max<VkDeviceSize>(1, vertices.size() * sizeof(Vertex));
        const VkBufferCreateInfo buffer_info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, size,
                                             VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                             VK_SHARING_MODE_EXCLUSIVE, 0, nullptr};
        check(vkCreateBuffer(context_->device(), &buffer_info, nullptr, &vertex_buffer_),
              "vkCreateBuffer");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(context_->device(), vertex_buffer_, &requirements);
        const VkMemoryAllocateInfo allocation_info{
            VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, requirements.size,
            memory_type(requirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
        check(vkAllocateMemory(context_->device(), &allocation_info, nullptr, &vertex_memory_),
              "vkAllocateMemory");
        check(vkBindBufferMemory(context_->device(), vertex_buffer_, vertex_memory_, 0),
              "vkBindBufferMemory");
        if (!vertices.empty()) {
            void* mapped = nullptr;
            check(vkMapMemory(context_->device(), vertex_memory_, 0, size, 0, &mapped),
                  "vkMapMemory");
            std::memcpy(mapped, vertices.data(), static_cast<std::size_t>(size));
            vkUnmapMemory(context_->device(), vertex_memory_);
        }
    }

    void create_commands() {
        const VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                                VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                                                context_->graphics_queue_family()};
        check(vkCreateCommandPool(context_->device(), &pool_info, nullptr, &command_pool_),
              "vkCreateCommandPool");
        command_buffers_.resize(framebuffers_.size());
        const VkCommandBufferAllocateInfo allocation_info{
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, command_pool_,
            VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            static_cast<std::uint32_t>(command_buffers_.size())};
        check(vkAllocateCommandBuffers(context_->device(), &allocation_info, command_buffers_.data()),
              "vkAllocateCommandBuffers");
    }

    void record_command(std::uint32_t image_index, float seconds) {
        VkCommandBuffer command = command_buffers_[image_index];
        check(vkResetCommandBuffer(command, 0), "vkResetCommandBuffer");
        const VkCommandBufferBeginInfo begin_info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                                  nullptr,
                                                  VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
                                                  nullptr};
        check(vkBeginCommandBuffer(command, &begin_info), "vkBeginCommandBuffer");
        const std::array clear_values{
            VkClearValue{{{clear_color_.red, clear_color_.green, clear_color_.blue,
                           clear_color_.alpha}}},
            VkClearValue{.depthStencil = {1.0F, 0}},
        };
        const VkRenderPassBeginInfo render_info{
            VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
            nullptr,
            render_pass_,
            framebuffers_[image_index],
            {{0, 0}, extent_},
            static_cast<std::uint32_t>(clear_values.size()),
            clear_values.data()};
        vkCmdBeginRenderPass(command, &render_info, VK_SUBPASS_CONTENTS_INLINE);
        constexpr VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(command, 0, 1, &vertex_buffer_, &offset);

        if (scene_3d_) {
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, scene_pipeline_);
            for (const auto& mesh : geometry_.meshes) {
                const PushConstants push{view_projection_, model_matrix(mesh.cube, seconds)};
                vkCmdPushConstants(command, scene_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0,
                                   sizeof(push), &push);
                vkCmdDraw(command, mesh.vertex_count, 1, mesh.first_vertex, 0);
            }
        }

        if (geometry_.ui_vertex_count != 0) {
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, ui_pipeline_);
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, ui_pipeline_layout_,
                                    0, 1, &text_descriptor_set_, 0, nullptr);
            vkCmdDraw(command, geometry_.ui_vertex_count, 1, geometry_.ui_first_vertex, 0);
        }
        vkCmdEndRenderPass(command);
        check(vkEndCommandBuffer(command), "vkEndCommandBuffer");
    }

    void create_synchronization() {
        constexpr std::size_t frame_count = 2;
        image_available_.resize(frame_count);
        render_finished_.resize(images_.size());
        fences_.resize(frame_count);
        images_in_flight_.resize(images_.size(), VK_NULL_HANDLE);
        const VkSemaphoreCreateInfo semaphore_info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr,
                                                   0};
        const VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr,
                                           VK_FENCE_CREATE_SIGNALED_BIT};
        for (std::size_t index = 0; index < frame_count; ++index) {
            check(vkCreateSemaphore(context_->device(), &semaphore_info, nullptr,
                                    &image_available_[index]),
                  "vkCreateSemaphore");
            check(vkCreateFence(context_->device(), &fence_info, nullptr, &fences_[index]),
                  "vkCreateFence");
        }
        for (auto& semaphore : render_finished_) {
            check(vkCreateSemaphore(context_->device(), &semaphore_info, nullptr, &semaphore),
                  "vkCreateSemaphore");
        }
    }

    void draw_frame() {
        VkFence fence = fences_[current_frame_];
        check(vkWaitForFences(context_->device(), 1, &fence, VK_TRUE,
                              std::numeric_limits<std::uint64_t>::max()),
              "vkWaitForFences");
        std::uint32_t image_index = 0;
        const VkResult acquire = vkAcquireNextImageKHR(
            context_->device(), swapchain_, std::numeric_limits<std::uint64_t>::max(),
            image_available_[current_frame_], VK_NULL_HANDLE, &image_index);
        if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) {
            check(acquire, "vkAcquireNextImageKHR");
        }
        if (images_in_flight_[image_index] != VK_NULL_HANDLE) {
            check(vkWaitForFences(context_->device(), 1, &images_in_flight_[image_index], VK_TRUE,
                                  std::numeric_limits<std::uint64_t>::max()),
                  "vkWaitForFences");
        }
        images_in_flight_[image_index] = fence;
        const float seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() -
                                                           start_time_)
                                  .count();
        record_command(image_index, seconds);
        check(vkResetFences(context_->device(), 1, &fence), "vkResetFences");
        constexpr VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        const VkSubmitInfo submit_info{
            VK_STRUCTURE_TYPE_SUBMIT_INFO,
            nullptr,
            1,
            &image_available_[current_frame_],
            &wait_stage,
            1,
            &command_buffers_[image_index],
            1,
            &render_finished_[image_index]};
        check(vkQueueSubmit(context_->graphics_queue(), 1, &submit_info, fence), "vkQueueSubmit");
        const VkPresentInfoKHR present_info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
                                            nullptr,
                                            1,
                                            &render_finished_[image_index],
                                            1,
                                            &swapchain_,
                                            &image_index,
                                            nullptr};
        const VkResult present = vkQueuePresentKHR(context_->present_queue(), &present_info);
        if (present != VK_SUCCESS && present != VK_SUBOPTIMAL_KHR) {
            check(present, "vkQueuePresentKHR");
        }
        current_frame_ = (current_frame_ + 1) % fences_.size();
    }

    void reset() noexcept {
        if (context_) {
            vkDeviceWaitIdle(context_->device());
            for (const auto fence : fences_) vkDestroyFence(context_->device(), fence, nullptr);
            for (const auto semaphore : render_finished_)
                vkDestroySemaphore(context_->device(), semaphore, nullptr);
            for (const auto semaphore : image_available_)
                vkDestroySemaphore(context_->device(), semaphore, nullptr);
            if (command_pool_ != VK_NULL_HANDLE)
                vkDestroyCommandPool(context_->device(), command_pool_, nullptr);
            if (vertex_buffer_ != VK_NULL_HANDLE)
                vkDestroyBuffer(context_->device(), vertex_buffer_, nullptr);
            if (vertex_memory_ != VK_NULL_HANDLE)
                vkFreeMemory(context_->device(), vertex_memory_, nullptr);
            for (const auto framebuffer : framebuffers_)
                vkDestroyFramebuffer(context_->device(), framebuffer, nullptr);
            if (scene_pipeline_ != VK_NULL_HANDLE)
                vkDestroyPipeline(context_->device(), scene_pipeline_, nullptr);
            if (ui_pipeline_ != VK_NULL_HANDLE)
                vkDestroyPipeline(context_->device(), ui_pipeline_, nullptr);
            if (scene_pipeline_layout_ != VK_NULL_HANDLE)
                vkDestroyPipelineLayout(context_->device(), scene_pipeline_layout_, nullptr);
            if (ui_pipeline_layout_ != VK_NULL_HANDLE)
                vkDestroyPipelineLayout(context_->device(), ui_pipeline_layout_, nullptr);
            if (text_descriptor_pool_ != VK_NULL_HANDLE)
                vkDestroyDescriptorPool(context_->device(), text_descriptor_pool_, nullptr);
            if (text_descriptor_layout_ != VK_NULL_HANDLE)
                vkDestroyDescriptorSetLayout(context_->device(), text_descriptor_layout_, nullptr);
            if (text_sampler_ != VK_NULL_HANDLE)
                vkDestroySampler(context_->device(), text_sampler_, nullptr);
            if (text_image_view_ != VK_NULL_HANDLE)
                vkDestroyImageView(context_->device(), text_image_view_, nullptr);
            if (text_image_ != VK_NULL_HANDLE)
                vkDestroyImage(context_->device(), text_image_, nullptr);
            if (text_memory_ != VK_NULL_HANDLE)
                vkFreeMemory(context_->device(), text_memory_, nullptr);
            if (render_pass_ != VK_NULL_HANDLE)
                vkDestroyRenderPass(context_->device(), render_pass_, nullptr);
            for (const auto view : depth_views_)
                vkDestroyImageView(context_->device(), view, nullptr);
            for (const auto image : depth_images_)
                vkDestroyImage(context_->device(), image, nullptr);
            for (const auto memory : depth_memories_)
                vkFreeMemory(context_->device(), memory, nullptr);
            for (const auto view : image_views_)
                vkDestroyImageView(context_->device(), view, nullptr);
            if (swapchain_ != VK_NULL_HANDLE)
                vkDestroySwapchainKHR(context_->device(), swapchain_, nullptr);
            context_.reset();
        }
        if (window_ != nullptr) glfwDestroyWindow(window_);
        if (glfw_initialized_) glfwTerminate();
    }

    bool glfw_initialized_{false};
    GLFWwindow* window_{nullptr};
    std::optional<VulkanRenderer> context_{};
    VkSwapchainKHR swapchain_{VK_NULL_HANDLE};
    VkSurfaceFormatKHR surface_format_{};
    VkExtent2D extent_{};
    std::vector<VkImage> images_{};
    std::vector<VkImageView> image_views_{};
    VkFormat depth_format_{VK_FORMAT_UNDEFINED};
    std::vector<VkImage> depth_images_{};
    std::vector<VkDeviceMemory> depth_memories_{};
    std::vector<VkImageView> depth_views_{};
    VkRenderPass render_pass_{VK_NULL_HANDLE};
    VkPipelineLayout ui_pipeline_layout_{VK_NULL_HANDLE};
    VkPipeline ui_pipeline_{VK_NULL_HANDLE};
    VkPipelineLayout scene_pipeline_layout_{VK_NULL_HANDLE};
    VkPipeline scene_pipeline_{VK_NULL_HANDLE};
    VkImage text_image_{VK_NULL_HANDLE};
    VkDeviceMemory text_memory_{VK_NULL_HANDLE};
    VkImageView text_image_view_{VK_NULL_HANDLE};
    VkSampler text_sampler_{VK_NULL_HANDLE};
    VkDescriptorSetLayout text_descriptor_layout_{VK_NULL_HANDLE};
    VkDescriptorPool text_descriptor_pool_{VK_NULL_HANDLE};
    VkDescriptorSet text_descriptor_set_{VK_NULL_HANDLE};
    std::vector<VkFramebuffer> framebuffers_{};
    VkBuffer vertex_buffer_{VK_NULL_HANDLE};
    VkDeviceMemory vertex_memory_{VK_NULL_HANDLE};
    VkCommandPool command_pool_{VK_NULL_HANDLE};
    std::vector<VkCommandBuffer> command_buffers_{};
    std::vector<VkSemaphore> image_available_{};
    std::vector<VkSemaphore> render_finished_{};
    std::vector<VkFence> fences_{};
    std::vector<VkFence> images_in_flight_{};
    std::size_t current_frame_{0};
    Geometry geometry_{};
    TextAtlas text_atlas_{};
    std::optional<Scene3D> scene_3d_{};
    Color clear_color_{};
    Matrix4 view_projection_{identity_matrix()};
    std::chrono::steady_clock::time_point start_time_{};
    Scene scene_{};
    BrowserOptions options_{};
    std::filesystem::path shader_directory_{};
    std::optional<std::size_t> hovered_button_{};
    std::optional<std::size_t> pressed_button_{};
    double cursor_x_{};
    double cursor_y_{};
    std::exception_ptr input_error_{};
};

} // namespace

void VulkanBrowser::run(const Scene& scene, const std::string& title,
                        const BrowserOptions& options) const {
    BrowserRuntime runtime;
    runtime.initialize(scene, title, options);
    runtime.event_loop(options.frame_limit);
}

} // namespace t_caret::engine
