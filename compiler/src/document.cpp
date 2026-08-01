#include <t_caret/compiler/document.hpp>

#include <t_caret/compiler/lexer.hpp>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace t_caret::compiler {
namespace {

[[nodiscard]] int hex_digit(char value) noexcept {
    if (value >= '0' && value <= '9') {
        return value - '0';
    }
    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }
    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }
    return -1;
}

[[nodiscard]] bool continues_script_expression(TokenKind kind) noexcept {
    switch (kind) {
    case TokenKind::Equal:
    case TokenKind::Plus:
    case TokenKind::Minus:
    case TokenKind::Star:
    case TokenKind::Slash:
    case TokenKind::Percent:
    case TokenKind::EqualEqual:
    case TokenKind::BangEqual:
    case TokenKind::Less:
    case TokenKind::LessEqual:
    case TokenKind::Greater:
    case TokenKind::GreaterEqual:
    case TokenKind::AndAnd:
    case TokenKind::OrOr:
    case TokenKind::Dot:
        return true;
    default:
        return false;
    }
}

class DocumentParser final {
public:
    explicit DocumentParser(std::string_view source) : source_(source), tokens_(tokenize(source)) {}

    [[nodiscard]] UiDocument parse() {
        expect_word("app");
        UiDocument document;
        document.title = string_literal();
        expect(TokenKind::LeftBrace, "expected '{' after the application title");

        while (!check(TokenKind::RightBrace) && !check(TokenKind::EndOfFile)) {
            if (check_word("viewport")) {
                advance();
                expect(TokenKind::Colon, "expected ':' after viewport");
                const auto values = number_list(2);
                document.viewport_width = values[0];
                document.viewport_height = values[1];
                expect(TokenKind::Semicolon, "expected ';' after viewport");
            } else if (check_word("background")) {
                advance();
                expect(TokenKind::Colon, "expected ':' after background");
                document.background = color_literal();
                expect(TokenKind::Semicolon, "expected ';' after background");
            } else if (check_word("scene3d")) {
                if (document.scene_3d) {
                    fail(current(), "an application may contain only one scene3d block");
                }
                document.scene_3d = scene_3d();
            } else if (check_word("font")) {
                document.fonts.push_back(font());
            } else if (check_word("state") || check_word("func") || check(TokenKind::KwFn)) {
                capture_script_declaration();
            } else {
                document.elements.push_back(element());
            }
        }

        expect(TokenKind::RightBrace, "expected '}' after the application body");
        expect(TokenKind::EndOfFile, "unexpected tokens after the application body");
        if (document.viewport_width <= 0.0F || document.viewport_height <= 0.0F) {
            fail(previous(), "viewport dimensions must be positive");
        }
        document.script = compile_script(script_source_);
        return document;
    }

private:
    [[nodiscard]] UiFont font() {
        expect_word("font");
        UiFont result;
        result.name = string_literal();
        expect(TokenKind::LeftBrace, "expected '{' after font alias");
        while (!check(TokenKind::RightBrace) && !check(TokenKind::EndOfFile)) {
            const Token property = advance();
            if (!property.is(TokenKind::Identifier)) {
                fail(property, "expected a font property");
            }
            expect(TokenKind::Colon, "expected ':' after font property");
            if (property.lexeme == "family") {
                result.family = string_literal();
            } else if (property.lexeme == "source") {
                result.source = string_literal();
            } else if (property.lexeme == "weight") {
                result.weight = static_cast<int>(number());
            } else if (property.lexeme == "italic") {
                result.italic = boolean();
            } else {
                fail(property, "unknown font property '" + property.lexeme + "'");
            }
            expect(TokenKind::Semicolon, "expected ';' after font property");
        }
        expect(TokenKind::RightBrace, "expected '}' after font declaration");
        if (result.name.empty()) {
            fail(previous(), "font alias must not be empty");
        }
        if (result.family.empty() && result.source.empty()) {
            fail(previous(), "font requires a family or source");
        }
        if (result.weight < 100 || result.weight > 900) {
            fail(previous(), "font weight must be between 100 and 900");
        }
        return result;
    }

    [[nodiscard]] UiScene3D scene_3d() {
        expect_word("scene3d");
        expect(TokenKind::LeftBrace, "expected '{' after scene3d");
        UiScene3D scene;
        while (!check(TokenKind::RightBrace) && !check(TokenKind::EndOfFile)) {
            if (match_word("cube")) {
                scene.cubes.push_back(cube());
                continue;
            }
            const Token property = advance();
            if (!property.is(TokenKind::Identifier)) {
                fail(property, "expected a scene3d property or cube");
            }
            expect(TokenKind::Colon, "expected ':' after scene3d property");
            if (property.lexeme == "camera") {
                scene.camera = vector_3();
            } else if (property.lexeme == "target") {
                scene.target = vector_3();
            } else if (property.lexeme == "fov") {
                scene.field_of_view_degrees = number();
            } else {
                fail(property, "unknown scene3d property '" + property.lexeme + "'");
            }
            expect(TokenKind::Semicolon, "expected ';' after scene3d property");
        }
        expect(TokenKind::RightBrace, "expected '}' after scene3d");
        if (scene.cubes.empty()) {
            fail(previous(), "scene3d must contain at least one cube");
        }
        if (scene.field_of_view_degrees <= 1.0F || scene.field_of_view_degrees >= 179.0F) {
            fail(previous(), "scene3d fov must be between 1 and 179 degrees");
        }
        return scene;
    }

    [[nodiscard]] UiMesh3D cube() {
        expect(TokenKind::LeftBrace, "expected '{' after cube");
        UiMesh3D mesh;
        while (!check(TokenKind::RightBrace) && !check(TokenKind::EndOfFile)) {
            const Token property = advance();
            if (!property.is(TokenKind::Identifier)) {
                fail(property, "expected a cube property");
            }
            expect(TokenKind::Colon, "expected ':' after cube property");
            if (property.lexeme == "position") {
                mesh.position = vector_3();
            } else if (property.lexeme == "rotation") {
                mesh.rotation_degrees = vector_3();
            } else if (property.lexeme == "spin") {
                mesh.spin_degrees_per_second = vector_3();
            } else if (property.lexeme == "scale") {
                mesh.scale = vector_3();
            } else if (property.lexeme == "color") {
                mesh.color = color_literal();
            } else {
                fail(property, "unknown cube property '" + property.lexeme + "'");
            }
            expect(TokenKind::Semicolon, "expected ';' after cube property");
        }
        expect(TokenKind::RightBrace, "expected '}' after cube");
        if (mesh.scale.x <= 0.0F || mesh.scale.y <= 0.0F || mesh.scale.z <= 0.0F) {
            fail(previous(), "cube scale components must be positive");
        }
        return mesh;
    }

    [[nodiscard]] UiVec3 vector_3() {
        const auto values = number_list(3);
        return {values[0], values[1], values[2]};
    }

    [[nodiscard]] UiElement element() {
        UiElement result;
        if (match_word("panel")) {
            result.kind = UiElementKind::Panel;
        } else if (match_word("text")) {
            result.kind = UiElementKind::Text;
            result.content = string_literal();
        } else if (match_word("button")) {
            result.kind = UiElementKind::Button;
            result.content = string_literal();
        } else {
            fail(current(), "expected panel, text, or button");
        }

        expect(TokenKind::LeftBrace, "expected '{' after UI element");
        while (!check(TokenKind::RightBrace) && !check(TokenKind::EndOfFile)) {
            if (check_word("panel") || check_word("text") || check_word("button")) {
                if (result.kind != UiElementKind::Panel) {
                    fail(current(), "only panels may contain child elements");
                }
                result.children.push_back(element());
                continue;
            }

            if (check_word("on")) {
                const Token event = advance();
                if (result.kind != UiElementKind::Button) {
                    fail(event, "only buttons may declare events");
                }
                expect_word("click");
                if (!result.on_click.empty()) {
                    fail(event, "a button may contain only one click handler");
                }
                result.on_click = "__click_" + std::to_string(event_count_++);
                script_source_ += "fn " + result.on_click + "() " + capture_script_block() + "\n";
                continue;
            }

            const Token property = advance();
            if (!property.is(TokenKind::Identifier)) {
                fail(property, "expected an element property");
            }
            expect(TokenKind::Colon, "expected ':' after property name");
            if (property.lexeme == "bounds") {
                const auto values = number_list(4);
                result.bounds = UiRect{values[0], values[1], values[2], values[3]};
            } else if (property.lexeme == "position") {
                const auto values = number_list(2);
                result.bounds.x = values[0];
                result.bounds.y = values[1];
            } else if (property.lexeme == "background") {
                result.background = color_literal();
            } else if (property.lexeme == "color") {
                result.foreground = color_literal();
            } else if (property.lexeme == "size") {
                result.font_size = number();
            } else if (property.lexeme == "font") {
                result.font = string_literal();
            } else {
                fail(property, "unknown UI property '" + property.lexeme + "'");
            }
            expect(TokenKind::Semicolon, "expected ';' after property value");
        }
        expect(TokenKind::RightBrace, "expected '}' after UI element");

        if ((result.kind == UiElementKind::Panel || result.kind == UiElementKind::Button) &&
            (result.bounds.width <= 0.0F || result.bounds.height <= 0.0F)) {
            fail(previous(), "panel and button bounds must have positive dimensions");
        }
        if (result.font_size <= 0.0F) {
            fail(previous(), "font size must be positive");
        }
        return result;
    }

    void capture_script_declaration() {
        const std::size_t begin = cursor_;
        if (check_word("state")) {
            std::size_t depth = 0;
            while (!check(TokenKind::EndOfFile)) {
                if (depth == 0 && (check(TokenKind::Semicolon) || check(TokenKind::RightBrace) ||
                                   (cursor_ != begin && current().span.begin.line >
                                    previous().span.end.line &&
                                    !continues_script_expression(previous().kind) &&
                                    previous().lexeme != "and" && previous().lexeme != "or" &&
                                    previous().lexeme != "not"))) {
                    if (check(TokenKind::Semicolon)) advance();
                    break;
                }
                const Token token = advance();
                if (token.is(TokenKind::LeftParen) || token.is(TokenKind::LeftBracket) ||
                    token.is(TokenKind::LeftBrace)) {
                    ++depth;
                } else if ((token.is(TokenKind::RightParen) || token.is(TokenKind::RightBracket) ||
                            token.is(TokenKind::RightBrace)) && depth != 0) {
                    --depth;
                }
            }
        } else {
            bool found_block = false;
            std::size_t depth = 0;
            while (!check(TokenKind::EndOfFile)) {
                const Token token = advance();
                if (token.is(TokenKind::LeftBrace)) {
                    found_block = true;
                    ++depth;
                } else if (token.is(TokenKind::RightBrace) && found_block) {
                    if (--depth == 0) break;
                }
            }
            if (!found_block || depth != 0) {
                fail(current(), "unterminated function declaration");
            }
        }
        append_script_tokens(begin, cursor_);
    }

    [[nodiscard]] std::string capture_script_block() {
        const std::size_t begin = cursor_;
        expect(TokenKind::LeftBrace, "expected '{' after click event");
        std::size_t depth = 1;
        while (depth != 0 && !check(TokenKind::EndOfFile)) {
            const Token token = advance();
            if (token.is(TokenKind::LeftBrace)) ++depth;
            else if (token.is(TokenKind::RightBrace)) --depth;
        }
        if (depth != 0) fail(current(), "unterminated click handler");
        return tokens_text(begin, cursor_);
    }

    void append_script_tokens(std::size_t begin, std::size_t end) {
        script_source_ += tokens_text(begin, end);
        script_source_.push_back('\n');
    }

    [[nodiscard]] std::string tokens_text(std::size_t begin, std::size_t end) const {
        if (begin == end) return {};
        const std::size_t first = tokens_[begin].span.begin.offset;
        const std::size_t last = tokens_[end - 1].span.end.offset;
        return std::string{source_.substr(first, last - first)};
    }

    [[nodiscard]] std::vector<float> number_list(std::size_t count) {
        expect(TokenKind::LeftBracket, "expected '['");
        std::vector<float> values;
        values.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            values.push_back(number());
            if (index + 1 < count) {
                expect(TokenKind::Comma, "expected ',' between numeric values");
            }
        }
        expect(TokenKind::RightBracket, "expected ']'");
        return values;
    }

    [[nodiscard]] float number() {
        const bool negative = check(TokenKind::Minus);
        if (negative) {
            advance();
        }
        const Token token = advance();
        if (!token.is(TokenKind::IntegerLiteral) && !token.is(TokenKind::FloatLiteral)) {
            fail(token, "expected a numeric literal");
        }
        std::string text;
        text.reserve(token.lexeme.size());
        for (const char value : token.lexeme) {
            if (value != '_') {
                text.push_back(value);
            }
        }
        float result{};
        const auto [end, error] =
            std::from_chars(text.data(), text.data() + text.size(), result);
        if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(result)) {
            fail(token, "invalid numeric literal");
        }
        return negative ? -result : result;
    }

    [[nodiscard]] bool boolean() {
        const Token token = advance();
        if (token.is(TokenKind::KwTrue)) {
            return true;
        }
        if (token.is(TokenKind::KwFalse)) {
            return false;
        }
        fail(token, "expected true or false");
    }

    [[nodiscard]] UiColor color_literal() {
        const Token token = advance();
        if (!token.is(TokenKind::StringLiteral)) {
            fail(token, "expected a color string such as \"#1d4ed8\"");
        }
        const std::string value = decode_string(token);
        if (value.size() != 7 && value.size() != 9) {
            fail(token, "colors must use #RRGGBB or #RRGGBBAA");
        }
        if (value[0] != '#') {
            fail(token, "colors must begin with '#'");
        }

        std::uint32_t packed = 0;
        for (std::size_t index = 1; index < value.size(); ++index) {
            const int digit = hex_digit(value[index]);
            if (digit < 0) {
                fail(token, "color contains a non-hexadecimal digit");
            }
            packed = (packed << 4U) | static_cast<std::uint32_t>(digit);
        }
        if (value.size() == 7) {
            packed = (packed << 8U) | 0xFFU;
        }
        constexpr float divisor = 255.0F;
        return UiColor{
            static_cast<float>((packed >> 24U) & 0xFFU) / divisor,
            static_cast<float>((packed >> 16U) & 0xFFU) / divisor,
            static_cast<float>((packed >> 8U) & 0xFFU) / divisor,
            static_cast<float>(packed & 0xFFU) / divisor,
        };
    }

    [[nodiscard]] std::string string_literal() {
        const Token token = advance();
        if (!token.is(TokenKind::StringLiteral)) {
            fail(token, "expected a string literal");
        }
        return decode_string(token);
    }

    [[nodiscard]] static std::string decode_string(const Token& token) {
        std::string result;
        for (std::size_t index = 1; index + 1 < token.lexeme.size(); ++index) {
            char value = token.lexeme[index];
            if (value == '\\' && index + 1 < token.lexeme.size() - 1) {
                value = token.lexeme[++index];
                switch (value) {
                case 'n':
                    result.push_back('\n');
                    break;
                case 't':
                    result.push_back('\t');
                    break;
                case '\\':
                    result.push_back('\\');
                    break;
                case '\"':
                    result.push_back('\"');
                    break;
                default:
                    result.push_back('\\');
                    result.push_back(value);
                    break;
                }
            } else {
                result.push_back(value);
            }
        }
        return result;
    }

    [[nodiscard]] bool check(TokenKind kind) const noexcept {
        return current().kind == kind;
    }

    [[nodiscard]] bool check_word(std::string_view word) const noexcept {
        return current().is(TokenKind::Identifier) && current().lexeme == word;
    }

    bool match_word(std::string_view word) noexcept {
        if (!check_word(word)) {
            return false;
        }
        ++cursor_;
        return true;
    }

    void expect_word(std::string_view word) {
        if (!match_word(word)) {
            fail(current(), "expected '" + std::string{word} + "'");
        }
    }

    Token expect(TokenKind kind, std::string_view message) {
        if (!check(kind)) {
            fail(current(), std::string{message});
        }
        return advance();
    }

    Token advance() noexcept {
        return tokens_[cursor_++];
    }

    [[nodiscard]] const Token& current() const noexcept { return tokens_[cursor_]; }
    [[nodiscard]] const Token& previous() const noexcept { return tokens_[cursor_ - 1]; }

    [[noreturn]] static void fail(const Token& token, std::string message) {
        throw ParseError{std::move(message), token.span.begin.line, token.span.begin.column};
    }

    std::string_view source_;
    std::vector<Token> tokens_;
    std::size_t cursor_{0};
    std::string script_source_{};
    std::size_t event_count_{};
};

} // namespace

ParseError::ParseError(std::string message, std::size_t line, std::size_t column)
    : std::runtime_error{std::move(message)}, line_{line}, column_{column} {}

UiDocument parse_ui_document(std::string_view source) {
    return DocumentParser{source}.parse();
}

} // namespace t_caret::compiler
