#include <t_caret/compiler/lexer.hpp>

#include <array>
#include <string_view>
#include <utility>

namespace t_caret::compiler {
namespace {

using Keyword = std::pair<std::string_view, TokenKind>;

constexpr auto keywords = std::to_array<Keyword>({
    {"as", TokenKind::KwAs},
    {"async", TokenKind::KwAsync},
    {"await", TokenKind::KwAwait},
    {"bool", TokenKind::KwBool},
    {"break", TokenKind::KwBreak},
    {"case", TokenKind::KwCase},
    {"char", TokenKind::KwChar},
    {"class", TokenKind::KwClass},
    {"const", TokenKind::KwConst},
    {"continue", TokenKind::KwContinue},
    {"else", TokenKind::KwElse},
    {"enum", TokenKind::KwEnum},
    {"f32", TokenKind::KwF32},
    {"f64", TokenKind::KwF64},
    {"false", TokenKind::KwFalse},
    {"fn", TokenKind::KwFn},
    {"for", TokenKind::KwFor},
    {"i8", TokenKind::KwI8},
    {"i16", TokenKind::KwI16},
    {"i32", TokenKind::KwI32},
    {"i64", TokenKind::KwI64},
    {"if", TokenKind::KwIf},
    {"impl", TokenKind::KwImpl},
    {"import", TokenKind::KwImport},
    {"in", TokenKind::KwIn},
    {"interface", TokenKind::KwInterface},
    {"let", TokenKind::KwLet},
    {"match", TokenKind::KwMatch},
    {"module", TokenKind::KwModule},
    {"mut", TokenKind::KwMut},
    {"null", TokenKind::KwNull},
    {"private", TokenKind::KwPrivate},
    {"protected", TokenKind::KwProtected},
    {"public", TokenKind::KwPublic},
    {"ref", TokenKind::KwRef},
    {"return", TokenKind::KwReturn},
    {"safe", TokenKind::KwSafe},
    {"self", TokenKind::KwSelf},
    {"shared", TokenKind::KwShared},
    {"static", TokenKind::KwStatic},
    {"string", TokenKind::KwString},
    {"struct", TokenKind::KwStruct},
    {"trait", TokenKind::KwTrait},
    {"true", TokenKind::KwTrue},
    {"u8", TokenKind::KwU8},
    {"u16", TokenKind::KwU16},
    {"u32", TokenKind::KwU32},
    {"u64", TokenKind::KwU64},
    {"unique", TokenKind::KwUnique},
    {"unsafe", TokenKind::KwUnsafe},
    {"var", TokenKind::KwVar},
    {"void", TokenKind::KwVoid},
    {"while", TokenKind::KwWhile},
});

[[nodiscard]] constexpr bool is_ascii_alpha(char value) noexcept {
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

[[nodiscard]] constexpr bool is_ascii_digit(char value) noexcept {
    return value >= '0' && value <= '9';
}

[[nodiscard]] constexpr bool is_identifier_start(char value) noexcept {
    return is_ascii_alpha(value) || value == '_';
}

[[nodiscard]] constexpr bool is_identifier_continue(char value) noexcept {
    return is_identifier_start(value) || is_ascii_digit(value);
}

class Lexer final {
public:
    explicit Lexer(std::string_view source) noexcept : source_(source) {}

    [[nodiscard]] std::vector<Token> run() {
        while (!at_end()) {
            skip_whitespace();
            if (at_end()) {
                break;
            }

            token_start_ = position();
            token_start_offset_ = offset_;
            scan_token();
        }

        const auto end = position();
        tokens_.push_back(Token{TokenKind::EndOfFile, {}, SourceSpan{end, end}});
        return std::move(tokens_);
    }

private:
    [[nodiscard]] bool at_end() const noexcept {
        return offset_ >= source_.size();
    }

    [[nodiscard]] char peek(std::size_t lookahead = 0) const noexcept {
        const auto position = offset_ + lookahead;
        return position < source_.size() ? source_[position] : '\0';
    }

    char advance() noexcept {
        const char value = source_[offset_++];
        if (value == '\n') {
            ++line_;
            column_ = 1;
        } else {
            ++column_;
        }
        return value;
    }

    bool match(char expected) noexcept {
        if (at_end() || peek() != expected) {
            return false;
        }
        advance();
        return true;
    }

    [[nodiscard]] SourcePosition position() const noexcept {
        return SourcePosition{offset_, line_, column_};
    }

    void emit(TokenKind kind) {
        tokens_.push_back(Token{
            kind,
            std::string{source_.substr(token_start_offset_, offset_ - token_start_offset_)},
            SourceSpan{token_start_, position()},
        });
    }

    void skip_whitespace() noexcept {
        while (!at_end()) {
            switch (peek()) {
            case ' ':
            case '\t':
            case '\r':
            case '\n':
                advance();
                break;
            default:
                return;
            }
        }
    }

    void scan_token() {
        const char value = advance();
        if (is_identifier_start(value)) {
            scan_identifier();
            return;
        }
        if (is_ascii_digit(value)) {
            scan_number();
            return;
        }

        switch (value) {
        case '(':
            emit(TokenKind::LeftParen);
            break;
        case ')':
            emit(TokenKind::RightParen);
            break;
        case '{':
            emit(TokenKind::LeftBrace);
            break;
        case '}':
            emit(TokenKind::RightBrace);
            break;
        case '[':
            emit(TokenKind::LeftBracket);
            break;
        case ']':
            emit(TokenKind::RightBracket);
            break;
        case ',':
            emit(TokenKind::Comma);
            break;
        case '.':
            emit(TokenKind::Dot);
            break;
        case ';':
            emit(TokenKind::Semicolon);
            break;
        case '@':
            emit(TokenKind::At);
            break;
        case ':':
            emit(match(':') ? TokenKind::ColonColon : TokenKind::Colon);
            break;
        case '+':
            emit(match('=') ? TokenKind::PlusEqual : TokenKind::Plus);
            break;
        case '-':
            emit(match('>') ? TokenKind::Arrow
                            : match('=') ? TokenKind::MinusEqual : TokenKind::Minus);
            break;
        case '*':
            emit(match('=') ? TokenKind::StarEqual : TokenKind::Star);
            break;
        case '%':
            emit(match('=') ? TokenKind::PercentEqual : TokenKind::Percent);
            break;
        case '~':
            emit(TokenKind::Tilde);
            break;
        case '!':
            emit(match('=') ? TokenKind::BangEqual : TokenKind::Bang);
            break;
        case '=':
            emit(match('=') ? TokenKind::EqualEqual
                            : match('>') ? TokenKind::FatArrow : TokenKind::Equal);
            break;
        case '&':
            emit(match('&') ? TokenKind::AndAnd
                            : match('=') ? TokenKind::AmpersandEqual
                                         : TokenKind::Ampersand);
            break;
        case '|':
            emit(match('|') ? TokenKind::OrOr
                            : match('=') ? TokenKind::PipeEqual : TokenKind::Pipe);
            break;
        case '^':
            emit(match('=') ? TokenKind::CaretEqual : TokenKind::Caret);
            break;
        case '<':
            emit(match('<') ? TokenKind::ShiftLeft
                            : match('=') ? TokenKind::LessEqual : TokenKind::Less);
            break;
        case '>':
            emit(match('>') ? TokenKind::ShiftRight
                            : match('=') ? TokenKind::GreaterEqual : TokenKind::Greater);
            break;
        case '?':
            emit(match('?') ? TokenKind::QuestionQuestion
                            : match('.') ? TokenKind::QuestionDot : TokenKind::Question);
            break;
        case '/':
            scan_slash();
            break;
        case '"':
            scan_quoted('"', TokenKind::StringLiteral);
            break;
        case '\'':
            scan_quoted('\'', TokenKind::CharacterLiteral);
            break;
        default:
            emit(TokenKind::Invalid);
            break;
        }
    }

    void scan_identifier() {
        while (is_identifier_continue(peek())) {
            advance();
        }

        const auto text = source_.substr(token_start_offset_, offset_ - token_start_offset_);
        for (const auto& [keyword, kind] : keywords) {
            if (text == keyword) {
                emit(kind);
                return;
            }
        }
        emit(TokenKind::Identifier);
    }

    void scan_number() {
        while (is_ascii_digit(peek()) || peek() == '_') {
            advance();
        }

        bool is_float = false;
        if (peek() == '.' && is_ascii_digit(peek(1))) {
            is_float = true;
            advance();
            while (is_ascii_digit(peek()) || peek() == '_') {
                advance();
            }
        }

        if (peek() == 'e' || peek() == 'E') {
            const auto exponent_offset = offset_ + 1 + ((peek(1) == '+' || peek(1) == '-') ? 1 : 0);
            if (exponent_offset < source_.size() && is_ascii_digit(source_[exponent_offset])) {
                is_float = true;
                advance();
                if (peek() == '+' || peek() == '-') {
                    advance();
                }
                while (is_ascii_digit(peek()) || peek() == '_') {
                    advance();
                }
            }
        }

        emit(is_float ? TokenKind::FloatLiteral : TokenKind::IntegerLiteral);
    }

    void scan_slash() {
        if (match('/')) {
            while (!at_end() && peek() != '\n') {
                advance();
            }
            return;
        }

        if (match('*')) {
            std::size_t depth = 1;
            while (!at_end() && depth != 0) {
                if (peek() == '/' && peek(1) == '*') {
                    advance();
                    advance();
                    ++depth;
                } else if (peek() == '*' && peek(1) == '/') {
                    advance();
                    advance();
                    --depth;
                } else {
                    advance();
                }
            }
            if (depth != 0) {
                emit(TokenKind::Invalid);
            }
            return;
        }

        emit(match('=') ? TokenKind::SlashEqual : TokenKind::Slash);
    }

    void scan_quoted(char delimiter, TokenKind kind) {
        while (!at_end() && peek() != delimiter && peek() != '\n') {
            if (peek() == '\\') {
                advance();
                if (at_end() || peek() == '\n') {
                    emit(TokenKind::Invalid);
                    return;
                }
            }
            advance();
        }

        if (at_end() || peek() == '\n') {
            emit(TokenKind::Invalid);
            return;
        }

        advance();
        emit(kind);
    }

    std::string_view source_;
    std::vector<Token> tokens_;
    std::size_t offset_{0};
    std::size_t line_{1};
    std::size_t column_{1};
    std::size_t token_start_offset_{0};
    SourcePosition token_start_{};
};

} // namespace

std::vector<Token> tokenize(std::string_view source) {
    return Lexer{source}.run();
}

std::string_view token_kind_name(TokenKind kind) noexcept {
#define T_CARET_TOKEN_NAME(token)                                                                  \
    case TokenKind::token:                                                                         \
        return #token

    switch (kind) {
        T_CARET_TOKEN_NAME(EndOfFile);
        T_CARET_TOKEN_NAME(Invalid);
        T_CARET_TOKEN_NAME(Identifier);
        T_CARET_TOKEN_NAME(IntegerLiteral);
        T_CARET_TOKEN_NAME(FloatLiteral);
        T_CARET_TOKEN_NAME(StringLiteral);
        T_CARET_TOKEN_NAME(CharacterLiteral);
        T_CARET_TOKEN_NAME(KwAs);
        T_CARET_TOKEN_NAME(KwAsync);
        T_CARET_TOKEN_NAME(KwAwait);
        T_CARET_TOKEN_NAME(KwBool);
        T_CARET_TOKEN_NAME(KwBreak);
        T_CARET_TOKEN_NAME(KwCase);
        T_CARET_TOKEN_NAME(KwChar);
        T_CARET_TOKEN_NAME(KwClass);
        T_CARET_TOKEN_NAME(KwConst);
        T_CARET_TOKEN_NAME(KwContinue);
        T_CARET_TOKEN_NAME(KwElse);
        T_CARET_TOKEN_NAME(KwEnum);
        T_CARET_TOKEN_NAME(KwF32);
        T_CARET_TOKEN_NAME(KwF64);
        T_CARET_TOKEN_NAME(KwFalse);
        T_CARET_TOKEN_NAME(KwFn);
        T_CARET_TOKEN_NAME(KwFor);
        T_CARET_TOKEN_NAME(KwI8);
        T_CARET_TOKEN_NAME(KwI16);
        T_CARET_TOKEN_NAME(KwI32);
        T_CARET_TOKEN_NAME(KwI64);
        T_CARET_TOKEN_NAME(KwIf);
        T_CARET_TOKEN_NAME(KwImpl);
        T_CARET_TOKEN_NAME(KwImport);
        T_CARET_TOKEN_NAME(KwIn);
        T_CARET_TOKEN_NAME(KwInterface);
        T_CARET_TOKEN_NAME(KwLet);
        T_CARET_TOKEN_NAME(KwMatch);
        T_CARET_TOKEN_NAME(KwModule);
        T_CARET_TOKEN_NAME(KwMut);
        T_CARET_TOKEN_NAME(KwNull);
        T_CARET_TOKEN_NAME(KwPrivate);
        T_CARET_TOKEN_NAME(KwProtected);
        T_CARET_TOKEN_NAME(KwPublic);
        T_CARET_TOKEN_NAME(KwRef);
        T_CARET_TOKEN_NAME(KwReturn);
        T_CARET_TOKEN_NAME(KwSafe);
        T_CARET_TOKEN_NAME(KwSelf);
        T_CARET_TOKEN_NAME(KwShared);
        T_CARET_TOKEN_NAME(KwStatic);
        T_CARET_TOKEN_NAME(KwString);
        T_CARET_TOKEN_NAME(KwStruct);
        T_CARET_TOKEN_NAME(KwTrait);
        T_CARET_TOKEN_NAME(KwTrue);
        T_CARET_TOKEN_NAME(KwU8);
        T_CARET_TOKEN_NAME(KwU16);
        T_CARET_TOKEN_NAME(KwU32);
        T_CARET_TOKEN_NAME(KwU64);
        T_CARET_TOKEN_NAME(KwUnique);
        T_CARET_TOKEN_NAME(KwUnsafe);
        T_CARET_TOKEN_NAME(KwVar);
        T_CARET_TOKEN_NAME(KwVoid);
        T_CARET_TOKEN_NAME(KwWhile);
        T_CARET_TOKEN_NAME(LeftParen);
        T_CARET_TOKEN_NAME(RightParen);
        T_CARET_TOKEN_NAME(LeftBrace);
        T_CARET_TOKEN_NAME(RightBrace);
        T_CARET_TOKEN_NAME(LeftBracket);
        T_CARET_TOKEN_NAME(RightBracket);
        T_CARET_TOKEN_NAME(Comma);
        T_CARET_TOKEN_NAME(Dot);
        T_CARET_TOKEN_NAME(Colon);
        T_CARET_TOKEN_NAME(Semicolon);
        T_CARET_TOKEN_NAME(Question);
        T_CARET_TOKEN_NAME(At);
        T_CARET_TOKEN_NAME(Plus);
        T_CARET_TOKEN_NAME(Minus);
        T_CARET_TOKEN_NAME(Star);
        T_CARET_TOKEN_NAME(Slash);
        T_CARET_TOKEN_NAME(Percent);
        T_CARET_TOKEN_NAME(Ampersand);
        T_CARET_TOKEN_NAME(Pipe);
        T_CARET_TOKEN_NAME(Caret);
        T_CARET_TOKEN_NAME(Tilde);
        T_CARET_TOKEN_NAME(Bang);
        T_CARET_TOKEN_NAME(Equal);
        T_CARET_TOKEN_NAME(Less);
        T_CARET_TOKEN_NAME(Greater);
        T_CARET_TOKEN_NAME(PlusEqual);
        T_CARET_TOKEN_NAME(MinusEqual);
        T_CARET_TOKEN_NAME(StarEqual);
        T_CARET_TOKEN_NAME(SlashEqual);
        T_CARET_TOKEN_NAME(PercentEqual);
        T_CARET_TOKEN_NAME(AmpersandEqual);
        T_CARET_TOKEN_NAME(PipeEqual);
        T_CARET_TOKEN_NAME(CaretEqual);
        T_CARET_TOKEN_NAME(EqualEqual);
        T_CARET_TOKEN_NAME(BangEqual);
        T_CARET_TOKEN_NAME(LessEqual);
        T_CARET_TOKEN_NAME(GreaterEqual);
        T_CARET_TOKEN_NAME(AndAnd);
        T_CARET_TOKEN_NAME(OrOr);
        T_CARET_TOKEN_NAME(Arrow);
        T_CARET_TOKEN_NAME(FatArrow);
        T_CARET_TOKEN_NAME(ColonColon);
        T_CARET_TOKEN_NAME(QuestionQuestion);
        T_CARET_TOKEN_NAME(QuestionDot);
        T_CARET_TOKEN_NAME(ShiftLeft);
        T_CARET_TOKEN_NAME(ShiftRight);
    }

#undef T_CARET_TOKEN_NAME
    return "Unknown";
}

} // namespace t_caret::compiler
