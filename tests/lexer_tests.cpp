#include <t_caret/compiler/lexer.hpp>

#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

namespace {

using t_caret::compiler::Token;
using t_caret::compiler::TokenKind;

bool expect_kinds(std::span<const Token> tokens, std::span<const TokenKind> expected) {
    if (tokens.size() != expected.size()) {
        std::cerr << "Expected " << expected.size() << " tokens, got " << tokens.size() << '\n';
        return false;
    }

    for (std::size_t index = 0; index < tokens.size(); ++index) {
        if (tokens[index].kind != expected[index]) {
            std::cerr << "Unexpected token at index " << index << ": "
                      << t_caret::compiler::token_kind_name(tokens[index].kind) << '\n';
            return false;
        }
    }
    return true;
}

} // namespace

int main() {
    using enum TokenKind;

    constexpr std::string_view source = R"(
safe fn add(lhs: i32, rhs: i32) -> i32 {
    /* comments may /* nest */ safely */
    let result = lhs + rhs;
    return result;
}
)";
    const auto tokens = t_caret::compiler::tokenize(source);
    constexpr TokenKind expected[] = {
        KwSafe,      KwFn,       Identifier, LeftParen, Identifier, Colon, KwI32,
        Comma,       Identifier, Colon,      KwI32,     RightParen, Arrow, KwI32,
        LeftBrace,   KwLet,      Identifier, Equal,     Identifier, Plus,  Identifier,
        Semicolon,   KwReturn,   Identifier, Semicolon, RightBrace, EndOfFile,
    };
    if (!expect_kinds(tokens, expected)) {
        return EXIT_FAILURE;
    }

    const auto literals = t_caret::compiler::tokenize("3.5e+2 \"caret\" 'T'");
    constexpr TokenKind expected_literals[] = {
        FloatLiteral, StringLiteral, CharacterLiteral, EndOfFile};
    if (!expect_kinds(literals, expected_literals)) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
