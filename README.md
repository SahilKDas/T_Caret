# T_Caret

T_Caret (`.tc`) is an experimental application language and native Vulkan renderer. It combines a
declarative UI document with a general-purpose scripting runtime, aiming to offer one language for
interface structure, styling, behavior, and GPU-rendered 3D scenes.

The repository is licensed under the GNU Lesser General Public License, version 2.1.

## Current features

- Nested panels, text, buttons, colors, fonts, and absolute positioning
- Vulkan 1.2 rendering with antialiased text
- Vulkan 3D scenes containing animated cubes, camera perspective, depth, and lighting
- Interactive buttons with hover, pressed, and click states
- Reactive application state and `{name}` text bindings
- Functions, parameters, recursion, local variables, `if`/`else`, `while`, `break`, `continue`,
  returns, expressions, and mutable assignment
- Arbitrary-precision integers, allowing the runtime to model an unbounded two-counter machine
- Lexer, parser, interpreter, renderer, and hidden-window smoke tests

## Reactive counter

```tc
app "Counter" {
    state count: i32 = 0;

    text "Count: {count}" {
        position: [40, 40];
        size: 32;
        color: "#FFFFFF";
    }

    button "Increment" {
        bounds: [40, 100, 180, 56];
        background: "#6D5DFB";
        color: "#FFFFFF";
        on click {
            count += 1;
        }
    }
}
```

Run the complete example with:

```powershell
.\build\t_caret_browser.exe .\examples\counter.tc
```

## Scripting

Scripts live directly inside an app. The interpreter supports unbounded loops and recursion; this,
together with arbitrary-precision integer state, makes the language Turing-complete. For example:

```tc
state result: i32 = 0;

fn factorial(value: i32) -> i32 {
    if (value <= 1) {
        return 1;
    }
    return value * factorial(value - 1);
}

fn calculate() {
    let index: i32 = 0;
    while (index < 10) {
        index += 1;
    }
    result = factorial(index);
}
```

The current type annotations document intent; runtime values are dynamically represented. Integer
values do not overflow because they use arbitrary precision.

## Project goals

- Complete, actively maintained language and engine documentation
- A tutorial video covering T_Caret application development
- A 30-day T_Caret hackathon with at least 20 participants
- A community of at least 50 active T_Caret developers
