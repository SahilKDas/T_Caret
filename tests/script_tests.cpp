#include <t_caret/compiler/script.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>

int main() {
    constexpr std::string_view source = R"(
state count: i32 = 0;
state answer: i32 = 0;
state huge: i32 = 999999999999999999999999999999;
state quotient: i32 = 0;
state remainder: i32 = 1;

fn factorial(value: i32) -> i32 {
    if (value <= 1) { return 1; }
    return value * factorial(value - 1);
}

fn run() {
    let index: i32 = 0;
    while (index < 5) {
        count += 1;
        index += 1;
    }
    answer = factorial(5);
    huge *= huge;
    quotient = huge / 999999999999999999999999999999;
    remainder = huge % 999999999999999999999999999999;
}
)";

    try {
        t_caret::compiler::ScriptRuntime runtime{t_caret::compiler::compile_script(source)};
        runtime.invoke("run");
        if (runtime.value("count") != "5" || runtime.value("answer") != "120" ||
            runtime.value("huge") !=
                "999999999999999999999999999998000000000000000000000000000001" ||
            runtime.value("quotient") != "999999999999999999999999999999" ||
            runtime.value("remainder") != "0" ||
            runtime.interpolate("count={count}, answer={answer}") != "count=5, answer=120") {
            std::cerr << "Script execution produced incorrect state\n";
            return EXIT_FAILURE;
        }
    } catch (const std::exception& error) {
        std::cerr << "Unexpected script failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    constexpr std::string_view modern_source = R"(
state profile: Json = { name: "Ada", flags: { active: true }, scores: [7, 9] }
state result: String = ""
state enabled: Bool = false
state data_type: String = ""
state item_count: Int = 0
state absent = nil

func run() {
    enabled = profile.flags.active and not false
    if enabled {
        result = profile.name + ":" + string(profile.scores[1])
    }
    data_type = type(profile)
    item_count = length(profile.scores)
}
)";

    try {
        t_caret::compiler::ScriptRuntime runtime{
            t_caret::compiler::compile_script(modern_source)};
        runtime.invoke("run");
        if (runtime.value("result") != "Ada:9" || runtime.value("enabled") != "true" ||
            runtime.value("data_type") != "Json" || runtime.value("item_count") != "2" ||
            runtime.value("absent") != "null" || runtime.value("profile.name") != "Ada" ||
            runtime.value("profile") !=
                R"({"flags":{"active":true},"name":"Ada","scores":[7,9]})" ||
            runtime.interpolate(R"(User \(profile.name), active={enabled})") !=
                "User Ada, active=true") {
            std::cerr << "Modern syntax or JSON execution produced incorrect state\n";
            return EXIT_FAILURE;
        }
    } catch (const t_caret::compiler::ScriptError& error) {
        std::cerr << "Unexpected modern script failure at " << error.line() << ':'
                  << error.column() << ": " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
