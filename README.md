# T_Caret

T_Caret (`.tc`) is an experimental application language and native Vulkan renderer. A document
describes UI, behavior, fonts, and GPU-rendered 3D scenes in one source file. The scripting surface
uses Swift-style declarations and interpolation, Lua-style lightweight statements and logical
operators, Rust-style numeric aliases and safety vocabulary, and C#-style structured blocks.

The repository is licensed under the GNU Lesser General Public License, version 2.1.

## Current features

- Nested panels, text, buttons, colors, native fonts, and absolute positioning
- Vulkan 1.2 rendering with antialiased text, depth, lighting, perspective cameras, and animated 3D
  cubes
- Interactive hover, pressed, and click states
- Reactive application state with Swift-style `\(path)` and legacy `{path}` text bindings
- `func` declarations, optional type annotations, newline-terminated statements, unparenthesized
  conditions, recursion, locals, loops, and mutable assignment
- Native `Int`, `Float`, `Bool`, `String`, `Json`, and null values
- JSON object/array literals with member and index access
- Arbitrary-precision integers and backward compatibility with `fn`, semicolons, parenthesized
  conditions, `&&`, `||`, `!`, `null`, and Rust numeric spellings such as `i32`
- Lexer, parser, interpreter, renderer, and hidden-window smoke tests

## Language example

```tc
app "Profile" {
    state profile: Json = { name: "Ada", active: true, scores: [7, 9, 12] }
    state clicks: Int = 0

    func increment() {
        if profile.active and not false {
            clicks += 1
        }
    }

    text "\(profile.name) · score \(profile.scores) · clicks \(clicks)" {
        position: [40, 40];
        size: 32;
        color: "#FFFFFF";
    }

    button "Increment" {
        bounds: [40, 100, 180, 56];
        background: "#6D5DFB";
        color: "#FFFFFF";
        on click {
            increment()
        }
    }
}
```

Script statements may end at a newline or with `;`. Declarative UI properties retain semicolons so
their boundary remains explicit inside compact element blocks.

Run the complete counter example with:

```powershell
.\build\t_caret_browser.exe .\examples\counter.tc
```

## Runtime values

| Canonical type | Compatible spellings / literals | Runtime behavior |
| --- | --- | --- |
| `Int` | `i8` through `i64`, `u8` through `u64` | Arbitrary precision; no integer overflow |
| `Float` | `f32`, `f64` | 64-bit floating point |
| `Bool` | `bool`, `true`, `false` | Native boolean with `and`, `or`, and `not` |
| `String` | `string`, `"text"` | UTF-8 source text |
| `Json` | `{ key: value }`, `[value]` | Recursive objects/arrays; `value.member` and `value[index]` access |
| null | `nil`, `null` | Absence of a value |

Annotations are optional, keeping prototypes lightweight; values retain their runtime type. The
built-ins `string(value)`, `bool(value)`, `type(value)`, and `length(value)` provide explicit
conversion and inspection. JSON serialization is deterministic, with object keys sorted.

## Compatibility example

The original Rust/C#-influenced surface remains valid:

```tc
state result: i32 = 0;

fn factorial(value: i32) -> i32 {
    if (value <= 1) { return 1; }
    return value * factorial(value - 1);
}
```

This makes existing `.tc` documents source-compatible while new code can use the lighter canonical
surface.
