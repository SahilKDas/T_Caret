#pragma once

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace t_caret::compiler {

class ScriptError final : public std::runtime_error {
public:
    ScriptError(std::string message, std::size_t line, std::size_t column);

    [[nodiscard]] std::size_t line() const noexcept { return line_; }
    [[nodiscard]] std::size_t column() const noexcept { return column_; }

private:
    std::size_t line_{};
    std::size_t column_{};
};

class ScriptProgram;

[[nodiscard]] std::shared_ptr<const ScriptProgram> compile_script(std::string_view source);

class ScriptRuntime final {
public:
    explicit ScriptRuntime(std::shared_ptr<const ScriptProgram> program);
    ~ScriptRuntime();

    ScriptRuntime(const ScriptRuntime&) = delete;
    ScriptRuntime& operator=(const ScriptRuntime&) = delete;
    ScriptRuntime(ScriptRuntime&&) noexcept;
    ScriptRuntime& operator=(ScriptRuntime&&) noexcept;

    void invoke(std::string_view function);
    [[nodiscard]] std::string interpolate(std::string_view text) const;
    [[nodiscard]] std::string value(std::string_view name) const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace t_caret::compiler
