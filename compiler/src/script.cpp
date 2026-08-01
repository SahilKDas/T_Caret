#include <t_caret/compiler/script.hpp>

#include <t_caret/compiler/lexer.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace t_caret::compiler {
namespace {

class BigInteger final {
public:
    BigInteger() = default;
    BigInteger(long long value) { // NOLINT(google-explicit-constructor)
        negative_ = value < 0;
        auto magnitude = negative_ ? static_cast<unsigned long long>(-(value + 1)) + 1ULL
                                   : static_cast<unsigned long long>(value);
        while (magnitude != 0) {
            digits_.push_back(static_cast<std::uint32_t>(magnitude % base));
            magnitude /= base;
        }
    }

    void append_decimal_digit(unsigned int digit) {
        multiply_small(10);
        add_small(digit);
    }

    [[nodiscard]] std::string str() const {
        if (digits_.empty()) return "0";
        std::string result = negative_ ? "-" : "";
        result += std::to_string(digits_.back());
        for (std::size_t index = digits_.size() - 1; index > 0; --index) {
            std::string part = std::to_string(digits_[index - 1]);
            result.append(9 - part.size(), '0');
            result += part;
        }
        return result;
    }

    [[nodiscard]] double to_double() const noexcept {
        double result = 0.0;
        for (std::size_t index = digits_.size(); index > 0; --index) {
            result = result * static_cast<double>(base) + digits_[index - 1];
        }
        return negative_ ? -result : result;
    }

    [[nodiscard]] BigInteger operator-() const {
        BigInteger result = *this;
        if (!result.digits_.empty()) result.negative_ = !result.negative_;
        return result;
    }

    friend bool operator==(const BigInteger& left, const BigInteger& right) = default;
    friend bool operator<(const BigInteger& left, const BigInteger& right) {
        if (left.negative_ != right.negative_) return left.negative_;
        const int comparison = absolute_compare(left, right);
        return left.negative_ ? comparison > 0 : comparison < 0;
    }
    friend bool operator>(const BigInteger& left, const BigInteger& right) { return right < left; }
    friend bool operator<=(const BigInteger& left, const BigInteger& right) { return !(right < left); }
    friend bool operator>=(const BigInteger& left, const BigInteger& right) { return !(left < right); }

    friend BigInteger operator+(const BigInteger& left, const BigInteger& right) {
        if (left.negative_ == right.negative_) {
            BigInteger result = absolute_add(left, right);
            result.negative_ = left.negative_;
            return result;
        }
        const int comparison = absolute_compare(left, right);
        if (comparison == 0) return {};
        BigInteger result = comparison > 0 ? absolute_subtract(left, right)
                                           : absolute_subtract(right, left);
        result.negative_ = comparison > 0 ? left.negative_ : right.negative_;
        return result;
    }
    friend BigInteger operator-(const BigInteger& left, const BigInteger& right) {
        return left + (-right);
    }
    friend BigInteger operator*(const BigInteger& left, const BigInteger& right) {
        BigInteger result;
        if (left.digits_.empty() || right.digits_.empty()) return result;
        result.digits_.assign(left.digits_.size() + right.digits_.size(), 0);
        for (std::size_t i = 0; i < left.digits_.size(); ++i) {
            std::uint64_t carry = 0;
            for (std::size_t j = 0; j < right.digits_.size() || carry != 0; ++j) {
                const std::uint64_t product = result.digits_[i + j] + carry +
                    (j < right.digits_.size()
                         ? static_cast<std::uint64_t>(left.digits_[i]) * right.digits_[j]
                         : 0ULL);
                result.digits_[i + j] = static_cast<std::uint32_t>(product % base);
                carry = product / base;
            }
        }
        result.negative_ = left.negative_ != right.negative_;
        result.normalize();
        return result;
    }
    friend BigInteger operator/(const BigInteger& left, const BigInteger& right) {
        return divide(left, right).first;
    }
    friend BigInteger operator%(const BigInteger& left, const BigInteger& right) {
        return divide(left, right).second;
    }

private:
    static constexpr std::uint64_t base = 1'000'000'000ULL;

    void normalize() noexcept {
        while (!digits_.empty() && digits_.back() == 0) digits_.pop_back();
        if (digits_.empty()) negative_ = false;
    }
    void multiply_small(std::uint32_t value) {
        std::uint64_t carry = 0;
        for (auto& digit : digits_) {
            const std::uint64_t product = static_cast<std::uint64_t>(digit) * value + carry;
            digit = static_cast<std::uint32_t>(product % base);
            carry = product / base;
        }
        if (carry != 0) digits_.push_back(static_cast<std::uint32_t>(carry));
    }
    void add_small(std::uint32_t value) {
        std::uint64_t carry = value;
        for (std::size_t index = 0; carry != 0; ++index) {
            if (index == digits_.size()) digits_.push_back(0);
            const std::uint64_t sum = digits_[index] + carry;
            digits_[index] = static_cast<std::uint32_t>(sum % base);
            carry = sum / base;
        }
    }
    [[nodiscard]] static int absolute_compare(const BigInteger& left,
                                              const BigInteger& right) noexcept {
        if (left.digits_.size() != right.digits_.size()) {
            return left.digits_.size() < right.digits_.size() ? -1 : 1;
        }
        for (std::size_t index = left.digits_.size(); index > 0; --index) {
            if (left.digits_[index - 1] != right.digits_[index - 1]) {
                return left.digits_[index - 1] < right.digits_[index - 1] ? -1 : 1;
            }
        }
        return 0;
    }
    [[nodiscard]] static BigInteger absolute_add(const BigInteger& left,
                                                 const BigInteger& right) {
        BigInteger result;
        const std::size_t size = std::max(left.digits_.size(), right.digits_.size());
        result.digits_.resize(size);
        std::uint64_t carry = 0;
        for (std::size_t index = 0; index < size; ++index) {
            const std::uint64_t sum = carry +
                (index < left.digits_.size() ? left.digits_[index] : 0ULL) +
                (index < right.digits_.size() ? right.digits_[index] : 0ULL);
            result.digits_[index] = static_cast<std::uint32_t>(sum % base);
            carry = sum / base;
        }
        if (carry != 0) result.digits_.push_back(static_cast<std::uint32_t>(carry));
        return result;
    }
    [[nodiscard]] static BigInteger absolute_subtract(const BigInteger& larger,
                                                      const BigInteger& smaller) {
        BigInteger result;
        result.digits_.resize(larger.digits_.size());
        std::int64_t borrow = 0;
        for (std::size_t index = 0; index < larger.digits_.size(); ++index) {
            std::int64_t difference = static_cast<std::int64_t>(larger.digits_[index]) - borrow -
                (index < smaller.digits_.size() ? smaller.digits_[index] : 0);
            if (difference < 0) {
                difference += static_cast<std::int64_t>(base);
                borrow = 1;
            } else {
                borrow = 0;
            }
            result.digits_[index] = static_cast<std::uint32_t>(difference);
        }
        result.normalize();
        return result;
    }
    [[nodiscard]] static BigInteger absolute_multiply_small(BigInteger value,
                                                            std::uint32_t multiplier) {
        value.negative_ = false;
        value.multiply_small(multiplier);
        return value;
    }
    [[nodiscard]] static std::pair<BigInteger, BigInteger> divide(const BigInteger& dividend,
                                                                  const BigInteger& divisor) {
        if (divisor.digits_.empty()) throw std::domain_error{"division by zero"};
        BigInteger absolute_dividend = dividend;
        BigInteger absolute_divisor = divisor;
        absolute_dividend.negative_ = false;
        absolute_divisor.negative_ = false;
        BigInteger quotient;
        quotient.digits_.assign(absolute_dividend.digits_.size(), 0);
        BigInteger remainder;
        for (std::size_t index = absolute_dividend.digits_.size(); index > 0; --index) {
            remainder.digits_.insert(remainder.digits_.begin(), absolute_dividend.digits_[index - 1]);
            remainder.normalize();
            std::uint32_t low = 0;
            std::uint32_t high = static_cast<std::uint32_t>(base - 1);
            std::uint32_t digit = 0;
            while (low <= high) {
                const std::uint32_t middle = low + (high - low) / 2;
                const BigInteger product = absolute_multiply_small(absolute_divisor, middle);
                if (absolute_compare(product, remainder) <= 0) {
                    digit = middle;
                    if (middle == static_cast<std::uint32_t>(base - 1)) break;
                    low = middle + 1;
                } else {
                    if (middle == 0) break;
                    high = middle - 1;
                }
            }
            quotient.digits_[index - 1] = digit;
            remainder = absolute_subtract(remainder,
                                          absolute_multiply_small(absolute_divisor, digit));
        }
        quotient.negative_ = dividend.negative_ != divisor.negative_;
        remainder.negative_ = dividend.negative_;
        quotient.normalize();
        remainder.normalize();
        return {quotient, remainder};
    }

    std::vector<std::uint32_t> digits_{};
    bool negative_{};
};

using Value = std::variant<std::monostate, BigInteger, double, bool, std::string>;

struct Expression;
struct Statement;
using ExpressionPtr = std::shared_ptr<Expression>;
using StatementPtr = std::shared_ptr<Statement>;

enum class ExpressionKind { Literal, Variable, Unary, Binary, Call };

struct Expression {
    ExpressionKind kind{ExpressionKind::Literal};
    SourcePosition position{};
    Value literal{};
    std::string name{};
    TokenKind operation{TokenKind::Invalid};
    ExpressionPtr left{};
    ExpressionPtr right{};
    std::vector<ExpressionPtr> arguments{};
};

enum class StatementKind { Block, Variable, Assignment, Expression, If, While, Return, Break,
                           Continue };

struct Statement {
    StatementKind kind{StatementKind::Block};
    SourcePosition position{};
    std::string name{};
    TokenKind operation{TokenKind::Invalid};
    ExpressionPtr expression{};
    ExpressionPtr condition{};
    StatementPtr first{};
    StatementPtr second{};
    std::vector<StatementPtr> statements{};
};

struct Function {
    std::vector<std::string> parameters{};
    StatementPtr body{};
    SourcePosition position{};
};

[[nodiscard]] std::string decode_string(const Token& token) {
    std::string result;
    for (std::size_t index = 1; index + 1 < token.lexeme.size(); ++index) {
        char value = token.lexeme[index];
        if (value != '\\' || index + 1 >= token.lexeme.size() - 1) {
            result.push_back(value);
            continue;
        }
        value = token.lexeme[++index];
        switch (value) {
        case 'n': result.push_back('\n'); break;
        case 'r': result.push_back('\r'); break;
        case 't': result.push_back('\t'); break;
        default: result.push_back(value); break;
        }
    }
    return result;
}

[[nodiscard]] std::string clean_number(std::string text) {
    std::erase(text, '_');
    return text;
}

} // namespace

class ScriptProgram final {
public:
    std::vector<std::pair<std::string, ExpressionPtr>> states{};
    std::unordered_map<std::string, Function> functions{};
};

namespace {

class ScriptParser final {
public:
    explicit ScriptParser(std::string_view source) : tokens_(tokenize(source)) {}

    [[nodiscard]] std::shared_ptr<const ScriptProgram> parse() {
        auto program = std::make_shared<ScriptProgram>();
        while (!check(TokenKind::EndOfFile)) {
            if (match_word("state")) {
                const Token name = expect(TokenKind::Identifier, "expected state name");
                optional_type();
                expect(TokenKind::Equal, "expected '=' after state name");
                auto initializer = expression();
                expect(TokenKind::Semicolon, "expected ';' after state declaration");
                const auto duplicate = std::ranges::find_if(
                    program->states, [&name](const auto& state) { return state.first == name.lexeme; });
                if (duplicate != program->states.end()) {
                    fail(name, "duplicate state '" + name.lexeme + "'");
                }
                program->states.emplace_back(name.lexeme, std::move(initializer));
            } else if (match(TokenKind::KwFn)) {
                function(*program);
            } else {
                fail(current(), "expected a state or function declaration");
            }
        }
        return program;
    }

private:
    void function(ScriptProgram& program) {
        const Token name = expect(TokenKind::Identifier, "expected function name");
        expect(TokenKind::LeftParen, "expected '(' after function name");
        Function result;
        result.position = name.span.begin;
        if (!check(TokenKind::RightParen)) {
            do {
                const Token parameter = expect(TokenKind::Identifier, "expected parameter name");
                result.parameters.push_back(parameter.lexeme);
                optional_type();
            } while (match(TokenKind::Comma));
        }
        expect(TokenKind::RightParen, "expected ')' after parameters");
        if (match(TokenKind::Arrow)) {
            type_name();
        }
        result.body = block();
        if (!program.functions.emplace(name.lexeme, std::move(result)).second) {
            fail(name, "duplicate function '" + name.lexeme + "'");
        }
    }

    [[nodiscard]] StatementPtr statement() {
        if (check(TokenKind::LeftBrace)) return block();
        if (match(TokenKind::KwLet) || match(TokenKind::KwVar)) return variable_statement();
        if (match(TokenKind::KwIf)) return if_statement();
        if (match(TokenKind::KwWhile)) return while_statement();
        if (match(TokenKind::KwReturn)) return return_statement();
        if (match(TokenKind::KwBreak)) {
            auto result = make_statement(StatementKind::Break, previous());
            expect(TokenKind::Semicolon, "expected ';' after break");
            return result;
        }
        if (match(TokenKind::KwContinue)) {
            auto result = make_statement(StatementKind::Continue, previous());
            expect(TokenKind::Semicolon, "expected ';' after continue");
            return result;
        }
        if (check(TokenKind::Identifier) && is_assignment(peek(1).kind)) {
            return assignment_statement();
        }
        auto result = make_statement(StatementKind::Expression, current());
        result->expression = expression();
        expect(TokenKind::Semicolon, "expected ';' after expression");
        return result;
    }

    [[nodiscard]] StatementPtr block() {
        const Token opening = expect(TokenKind::LeftBrace, "expected '{'");
        auto result = make_statement(StatementKind::Block, opening);
        while (!check(TokenKind::RightBrace) && !check(TokenKind::EndOfFile)) {
            result->statements.push_back(statement());
        }
        expect(TokenKind::RightBrace, "expected '}' after block");
        return result;
    }

    [[nodiscard]] StatementPtr variable_statement() {
        const Token name = expect(TokenKind::Identifier, "expected variable name");
        auto result = make_statement(StatementKind::Variable, name);
        result->name = name.lexeme;
        optional_type();
        expect(TokenKind::Equal, "expected '=' after variable name");
        result->expression = expression();
        expect(TokenKind::Semicolon, "expected ';' after variable declaration");
        return result;
    }

    [[nodiscard]] StatementPtr assignment_statement() {
        const Token name = advance();
        const Token operation = advance();
        auto result = make_statement(StatementKind::Assignment, name);
        result->name = name.lexeme;
        result->operation = operation.kind;
        result->expression = expression();
        expect(TokenKind::Semicolon, "expected ';' after assignment");
        return result;
    }

    [[nodiscard]] StatementPtr if_statement() {
        auto result = make_statement(StatementKind::If, previous());
        result->condition = parenthesized_expression();
        result->first = statement();
        if (match(TokenKind::KwElse)) result->second = statement();
        return result;
    }

    [[nodiscard]] StatementPtr while_statement() {
        auto result = make_statement(StatementKind::While, previous());
        result->condition = parenthesized_expression();
        result->first = statement();
        return result;
    }

    [[nodiscard]] StatementPtr return_statement() {
        auto result = make_statement(StatementKind::Return, previous());
        if (!check(TokenKind::Semicolon)) result->expression = expression();
        expect(TokenKind::Semicolon, "expected ';' after return");
        return result;
    }

    [[nodiscard]] ExpressionPtr parenthesized_expression() {
        expect(TokenKind::LeftParen, "expected '('");
        auto result = expression();
        expect(TokenKind::RightParen, "expected ')' after condition");
        return result;
    }

    [[nodiscard]] ExpressionPtr expression() { return logical_or(); }

    [[nodiscard]] ExpressionPtr logical_or() {
        auto result = logical_and();
        while (match(TokenKind::OrOr)) {
            const Token operation = previous();
            result = binary(std::move(result), operation, logical_and());
        }
        return result;
    }

    [[nodiscard]] ExpressionPtr logical_and() {
        auto result = equality();
        while (match(TokenKind::AndAnd)) {
            const Token operation = previous();
            result = binary(std::move(result), operation, equality());
        }
        return result;
    }

    [[nodiscard]] ExpressionPtr equality() {
        auto result = comparison();
        while (match(TokenKind::EqualEqual) || match(TokenKind::BangEqual)) {
            const Token operation = previous();
            result = binary(std::move(result), operation, comparison());
        }
        return result;
    }

    [[nodiscard]] ExpressionPtr comparison() {
        auto result = term();
        while (match(TokenKind::Less) || match(TokenKind::LessEqual) || match(TokenKind::Greater) ||
               match(TokenKind::GreaterEqual)) {
            const Token operation = previous();
            result = binary(std::move(result), operation, term());
        }
        return result;
    }

    [[nodiscard]] ExpressionPtr term() {
        auto result = factor();
        while (match(TokenKind::Plus) || match(TokenKind::Minus)) {
            const Token operation = previous();
            result = binary(std::move(result), operation, factor());
        }
        return result;
    }

    [[nodiscard]] ExpressionPtr factor() {
        auto result = unary();
        while (match(TokenKind::Star) || match(TokenKind::Slash) || match(TokenKind::Percent)) {
            const Token operation = previous();
            result = binary(std::move(result), operation, unary());
        }
        return result;
    }

    [[nodiscard]] ExpressionPtr unary() {
        if (match(TokenKind::Bang) || match(TokenKind::Minus) || match(TokenKind::Plus)) {
            const Token operation = previous();
            auto result = make_expression(ExpressionKind::Unary, operation);
            result->operation = operation.kind;
            result->right = unary();
            return result;
        }
        return call();
    }

    [[nodiscard]] ExpressionPtr call() {
        auto result = primary();
        while (match(TokenKind::LeftParen)) {
            if (result->kind != ExpressionKind::Variable) {
                fail(previous(), "only named functions may be called");
            }
            auto invocation = make_expression(ExpressionKind::Call, previous());
            invocation->name = result->name;
            if (!check(TokenKind::RightParen)) {
                do invocation->arguments.push_back(expression()); while (match(TokenKind::Comma));
            }
            expect(TokenKind::RightParen, "expected ')' after arguments");
            result = std::move(invocation);
        }
        return result;
    }

    [[nodiscard]] ExpressionPtr primary() {
        const Token token = advance();
        auto result = make_expression(ExpressionKind::Literal, token);
        if (token.is(TokenKind::IntegerLiteral)) {
            const std::string text = clean_number(token.lexeme);
            BigInteger number{};
            for (const char digit : text) {
                if (digit < '0' || digit > '9') fail(token, "invalid integer");
                number.append_decimal_digit(static_cast<unsigned int>(digit - '0'));
            }
            result->literal = number;
        } else if (token.is(TokenKind::FloatLiteral)) {
            try { result->literal = std::stod(clean_number(token.lexeme)); }
            catch (...) { fail(token, "invalid floating-point number"); }
        } else if (token.is(TokenKind::StringLiteral)) {
            result->literal = decode_string(token);
        } else if (token.is(TokenKind::KwTrue) || token.is(TokenKind::KwFalse)) {
            result->literal = token.is(TokenKind::KwTrue);
        } else if (token.is(TokenKind::KwNull)) {
            result->literal = std::monostate{};
        } else if (token.is(TokenKind::Identifier)) {
            result->kind = ExpressionKind::Variable;
            result->name = token.lexeme;
        } else if (token.is(TokenKind::LeftParen)) {
            result = expression();
            expect(TokenKind::RightParen, "expected ')' after expression");
        } else {
            fail(token, "expected an expression");
        }
        return result;
    }

    [[nodiscard]] static ExpressionPtr binary(ExpressionPtr left, const Token& operation,
                                               ExpressionPtr right) {
        auto result = make_expression(ExpressionKind::Binary, operation);
        result->left = std::move(left);
        result->right = std::move(right);
        result->operation = operation.kind;
        return result;
    }

    [[nodiscard]] static ExpressionPtr make_expression(ExpressionKind kind, const Token& token) {
        auto result = std::make_shared<Expression>();
        result->kind = kind;
        result->position = token.span.begin;
        return result;
    }

    [[nodiscard]] static StatementPtr make_statement(StatementKind kind, const Token& token) {
        auto result = std::make_shared<Statement>();
        result->kind = kind;
        result->position = token.span.begin;
        return result;
    }

    void optional_type() {
        if (match(TokenKind::Colon)) type_name();
    }

    void type_name() {
        const Token token = advance();
        if (token.is(TokenKind::EndOfFile) || token.is(TokenKind::LeftBrace) ||
            token.is(TokenKind::Equal) || token.is(TokenKind::Semicolon)) {
            fail(token, "expected a type name");
        }
    }

    [[nodiscard]] static bool is_assignment(TokenKind kind) noexcept {
        return kind == TokenKind::Equal || kind == TokenKind::PlusEqual ||
               kind == TokenKind::MinusEqual || kind == TokenKind::StarEqual ||
               kind == TokenKind::SlashEqual || kind == TokenKind::PercentEqual;
    }

    [[nodiscard]] bool check(TokenKind kind) const noexcept { return current().kind == kind; }
    [[nodiscard]] bool match(TokenKind kind) noexcept {
        if (!check(kind)) return false;
        ++cursor_;
        return true;
    }
    [[nodiscard]] bool match_word(std::string_view word) noexcept {
        if (!current().is(TokenKind::Identifier) || current().lexeme != word) return false;
        ++cursor_;
        return true;
    }
    Token expect(TokenKind kind, std::string_view message) {
        if (!check(kind)) fail(current(), std::string{message});
        return advance();
    }
    [[nodiscard]] Token advance() noexcept { return tokens_[cursor_++]; }
    [[nodiscard]] const Token& current() const noexcept { return tokens_[cursor_]; }
    [[nodiscard]] const Token& previous() const noexcept { return tokens_[cursor_ - 1]; }
    [[nodiscard]] const Token& peek(std::size_t distance) const noexcept {
        return tokens_[std::min(cursor_ + distance, tokens_.size() - 1)];
    }
    [[noreturn]] static void fail(const Token& token, std::string message) {
        throw ScriptError{std::move(message), token.span.begin.line, token.span.begin.column};
    }

    std::vector<Token> tokens_{};
    std::size_t cursor_{};
};

[[nodiscard]] std::string value_text(const Value& value) {
    if (const auto* integer = std::get_if<BigInteger>(&value)) return integer->str();
    if (const auto* number = std::get_if<double>(&value)) {
        std::string text = std::to_string(*number);
        while (text.size() > 1 && text.back() == '0') text.pop_back();
        if (!text.empty() && text.back() == '.') text.pop_back();
        return text;
    }
    if (const auto* boolean = std::get_if<bool>(&value)) return *boolean ? "true" : "false";
    if (const auto* string = std::get_if<std::string>(&value)) return *string;
    return "null";
}

[[nodiscard]] bool truthy(const Value& value) {
    if (std::holds_alternative<std::monostate>(value)) return false;
    if (const auto* boolean = std::get_if<bool>(&value)) return *boolean;
    if (const auto* integer = std::get_if<BigInteger>(&value)) return *integer != 0;
    if (const auto* number = std::get_if<double>(&value)) return *number != 0.0;
    return !std::get<std::string>(value).empty();
}

[[nodiscard]] double numeric(const Value& value, SourcePosition position) {
    if (const auto* integer = std::get_if<BigInteger>(&value)) return integer->to_double();
    if (const auto* number = std::get_if<double>(&value)) return *number;
    throw ScriptError{"expected a numeric value", position.line, position.column};
}

[[nodiscard]] bool both_integers(const Value& left, const Value& right) noexcept {
    return std::holds_alternative<BigInteger>(left) &&
           std::holds_alternative<BigInteger>(right);
}

} // namespace

class ScriptRuntime::Impl final {
public:
    explicit Impl(std::shared_ptr<const ScriptProgram> source) : program(std::move(source)) {
        if (!program) program = std::make_shared<ScriptProgram>();
        for (const auto& [name, expression] : program->states) {
            globals.emplace(name, evaluate(expression));
        }
    }

    void invoke(std::string_view name) { static_cast<void>(call(std::string{name}, {})); }

    [[nodiscard]] std::string lookup_text(std::string_view name) const {
        return value_text(lookup(std::string{name}, {0, 1, 1}));
    }

    [[nodiscard]] std::string interpolate(std::string_view text) const {
        std::string result;
        for (std::size_t index = 0; index < text.size();) {
            if (text[index] == '{' && index + 1 < text.size() && text[index + 1] == '{') {
                result.push_back('{');
                index += 2;
                continue;
            }
            if (text[index] == '}' && index + 1 < text.size() && text[index + 1] == '}') {
                result.push_back('}');
                index += 2;
                continue;
            }
            if (text[index] != '{') {
                result.push_back(text[index++]);
                continue;
            }
            const std::size_t closing = text.find('}', index + 1);
            if (closing == std::string_view::npos) {
                throw ScriptError{"unterminated text binding", 1, index + 1};
            }
            std::string name{text.substr(index + 1, closing - index - 1)};
            const auto first = name.find_first_not_of(" \t\r\n");
            const auto last = name.find_last_not_of(" \t\r\n");
            if (first == std::string::npos) throw ScriptError{"empty text binding", 1, index + 1};
            name = name.substr(first, last - first + 1);
            result += lookup_text(name);
            index = closing + 1;
        }
        return result;
    }

private:
    enum class FlowKind { Normal, Return, Break, Continue };
    struct Flow { FlowKind kind{FlowKind::Normal}; Value value{}; };

    [[nodiscard]] Value lookup(const std::string& name, SourcePosition position) const {
        for (auto frame = frames.rbegin(); frame != frames.rend(); ++frame) {
            if (const auto found = frame->find(name); found != frame->end()) return found->second;
        }
        if (const auto found = globals.find(name); found != globals.end()) return found->second;
        throw ScriptError{"unknown variable '" + name + "'", position.line, position.column};
    }

    void assign(const std::string& name, Value value, SourcePosition position) {
        for (auto frame = frames.rbegin(); frame != frames.rend(); ++frame) {
            if (const auto found = frame->find(name); found != frame->end()) {
                found->second = std::move(value);
                return;
            }
        }
        if (const auto found = globals.find(name); found != globals.end()) {
            found->second = std::move(value);
            return;
        }
        throw ScriptError{"assignment to unknown variable '" + name + "'", position.line,
                          position.column};
    }

    [[nodiscard]] Value evaluate(const ExpressionPtr& expression) {
        switch (expression->kind) {
        case ExpressionKind::Literal: return expression->literal;
        case ExpressionKind::Variable: return lookup(expression->name, expression->position);
        case ExpressionKind::Call: {
            std::vector<Value> arguments;
            arguments.reserve(expression->arguments.size());
            for (const auto& argument : expression->arguments) arguments.push_back(evaluate(argument));
            return call(expression->name, std::move(arguments));
        }
        case ExpressionKind::Unary: {
            const Value right = evaluate(expression->right);
            if (expression->operation == TokenKind::Bang) return !truthy(right);
            const double number = numeric(right, expression->position);
            if (expression->operation == TokenKind::Plus) return right;
            if (std::holds_alternative<BigInteger>(right)) {
                return -std::get<BigInteger>(right);
            }
            return -number;
        }
        case ExpressionKind::Binary: break;
        }

        const Value left = evaluate(expression->left);
        if (expression->operation == TokenKind::AndAnd && !truthy(left)) return false;
        if (expression->operation == TokenKind::OrOr && truthy(left)) return true;
        const Value right = evaluate(expression->right);
        switch (expression->operation) {
        case TokenKind::AndAnd: return truthy(right);
        case TokenKind::OrOr: return truthy(right);
        case TokenKind::Plus:
            if (std::holds_alternative<std::string>(left) ||
                std::holds_alternative<std::string>(right)) {
                return value_text(left) + value_text(right);
            }
            if (both_integers(left, right)) {
                return std::get<BigInteger>(left) + std::get<BigInteger>(right);
            }
            return numeric(left, expression->position) + numeric(right, expression->position);
        case TokenKind::Minus:
            if (both_integers(left, right)) {
                return std::get<BigInteger>(left) - std::get<BigInteger>(right);
            }
            return numeric(left, expression->position) - numeric(right, expression->position);
        case TokenKind::Star:
            if (both_integers(left, right)) {
                return std::get<BigInteger>(left) * std::get<BigInteger>(right);
            }
            return numeric(left, expression->position) * numeric(right, expression->position);
        case TokenKind::Slash: {
            const double divisor = numeric(right, expression->position);
            if (divisor == 0.0) throw ScriptError{"division by zero", expression->position.line,
                                                  expression->position.column};
            if (both_integers(left, right)) {
                return std::get<BigInteger>(left) / std::get<BigInteger>(right);
            }
            return numeric(left, expression->position) / divisor;
        }
        case TokenKind::Percent: {
            if (!both_integers(left, right)) {
                throw ScriptError{"remainder requires integers", expression->position.line,
                                  expression->position.column};
            }
            const auto divisor = std::get<BigInteger>(right);
            if (divisor == 0) throw ScriptError{"division by zero", expression->position.line,
                                                expression->position.column};
            return std::get<BigInteger>(left) % divisor;
        }
        case TokenKind::EqualEqual: return value_text(left) == value_text(right);
        case TokenKind::BangEqual: return value_text(left) != value_text(right);
        case TokenKind::Less:
            return numeric(left, expression->position) < numeric(right, expression->position);
        case TokenKind::LessEqual:
            return numeric(left, expression->position) <= numeric(right, expression->position);
        case TokenKind::Greater:
            return numeric(left, expression->position) > numeric(right, expression->position);
        case TokenKind::GreaterEqual:
            return numeric(left, expression->position) >= numeric(right, expression->position);
        default: break;
        }
        throw ScriptError{"unsupported binary operator '" +
                              std::string{token_kind_name(expression->operation)} + "'",
                          expression->position.line,
                          expression->position.column};
    }

    [[nodiscard]] Value call(const std::string& name, std::vector<Value> arguments) {
        if (name == "string") {
            if (arguments.size() != 1) throw ScriptError{"string expects one argument", 1, 1};
            return value_text(arguments.front());
        }
        const auto found = program->functions.find(name);
        if (found == program->functions.end()) {
            throw ScriptError{"unknown function '" + name + "'", 1, 1};
        }
        const Function& function = found->second;
        if (arguments.size() != function.parameters.size()) {
            throw ScriptError{"function '" + name + "' expects " +
                                  std::to_string(function.parameters.size()) + " arguments",
                              function.position.line, function.position.column};
        }
        frames.emplace_back();
        for (std::size_t index = 0; index < arguments.size(); ++index) {
            frames.back().emplace(function.parameters[index], std::move(arguments[index]));
        }
        const Flow flow = execute(function.body);
        frames.pop_back();
        if (flow.kind == FlowKind::Break || flow.kind == FlowKind::Continue) {
            throw ScriptError{"loop control escaped a function", function.position.line,
                              function.position.column};
        }
        return flow.value;
    }

    [[nodiscard]] Flow execute(const StatementPtr& statement) {
        switch (statement->kind) {
        case StatementKind::Block:
            for (const auto& child : statement->statements) {
                Flow flow = execute(child);
                if (flow.kind != FlowKind::Normal) return flow;
            }
            return {};
        case StatementKind::Variable:
            if (frames.empty()) frames.emplace_back();
            frames.back()[statement->name] = evaluate(statement->expression);
            return {};
        case StatementKind::Assignment: {
            Value result = evaluate(statement->expression);
            if (statement->operation != TokenKind::Equal) {
                const Value previous = lookup(statement->name, statement->position);
                auto synthetic = std::make_shared<Expression>();
                synthetic->kind = ExpressionKind::Binary;
                synthetic->position = statement->position;
                synthetic->left = std::make_shared<Expression>();
                synthetic->left->kind = ExpressionKind::Literal;
                synthetic->left->literal = previous;
                synthetic->right = std::make_shared<Expression>();
                synthetic->right->kind = ExpressionKind::Literal;
                synthetic->right->literal = result;
                switch (statement->operation) {
                case TokenKind::PlusEqual: synthetic->operation = TokenKind::Plus; break;
                case TokenKind::MinusEqual: synthetic->operation = TokenKind::Minus; break;
                case TokenKind::StarEqual: synthetic->operation = TokenKind::Star; break;
                case TokenKind::SlashEqual: synthetic->operation = TokenKind::Slash; break;
                case TokenKind::PercentEqual: synthetic->operation = TokenKind::Percent; break;
                default: break;
                }
                result = evaluate(synthetic);
            }
            assign(statement->name, std::move(result), statement->position);
            return {};
        }
        case StatementKind::Expression:
            static_cast<void>(evaluate(statement->expression));
            return {};
        case StatementKind::If:
            if (truthy(evaluate(statement->condition))) return execute(statement->first);
            if (statement->second) return execute(statement->second);
            return {};
        case StatementKind::While:
            while (truthy(evaluate(statement->condition))) {
                Flow flow = execute(statement->first);
                if (flow.kind == FlowKind::Return) return flow;
                if (flow.kind == FlowKind::Break) break;
            }
            return {};
        case StatementKind::Return:
            return {FlowKind::Return, statement->expression ? evaluate(statement->expression)
                                                            : Value{std::monostate{}}};
        case StatementKind::Break: return {FlowKind::Break, {}};
        case StatementKind::Continue: return {FlowKind::Continue, {}};
        }
        return {};
    }

    std::shared_ptr<const ScriptProgram> program{};
    std::unordered_map<std::string, Value> globals{};
    std::vector<std::unordered_map<std::string, Value>> frames{};
};

ScriptError::ScriptError(std::string message, std::size_t line, std::size_t column)
    : std::runtime_error{std::move(message)}, line_{line}, column_{column} {}

std::shared_ptr<const ScriptProgram> compile_script(std::string_view source) {
    return ScriptParser{source}.parse();
}

ScriptRuntime::ScriptRuntime(std::shared_ptr<const ScriptProgram> program)
    : impl_{std::make_unique<Impl>(std::move(program))} {}
ScriptRuntime::~ScriptRuntime() = default;
ScriptRuntime::ScriptRuntime(ScriptRuntime&&) noexcept = default;
ScriptRuntime& ScriptRuntime::operator=(ScriptRuntime&&) noexcept = default;
void ScriptRuntime::invoke(std::string_view function) { impl_->invoke(function); }
std::string ScriptRuntime::interpolate(std::string_view text) const {
    return impl_->interpolate(text);
}
std::string ScriptRuntime::value(std::string_view name) const { return impl_->lookup_text(name); }

} // namespace t_caret::compiler
