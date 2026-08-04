# T_Caret — C edition

T_Caret (`.tc`) is an experimental application language with a compact native renderer. This branch
is a complete C17 port: its lexer, document parser, arbitrary-precision script interpreter, reactive
UI, interactive buttons, font selection, and animated 3D cube renderer contain no C++ code or
runtime dependency.

The renderer uses the Win32/GDI API already included with Windows. On other systems the same
compiler, parser, and runtime build without third-party packages and the browser runs in headless
mode. The repository is licensed under the GNU Lesser General Public License, version 2.1.

## Features

- Nested panels, text, buttons, colors, fonts, and absolute positioning
- Animated 3D cubes with camera perspective and per-face lighting
- Interactive buttons and reactive `{name}` text bindings
- Functions, parameters, recursion, local variables, `if`/`else`, `while`, `break`, `continue`,
  returns, expressions, and mutable assignment
- Signed arbitrary-precision integers implemented in portable C
- Zero downloaded runtime dependencies and a source/build footprint below 0.1 GB

## Build and test

```powershell
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Run an example:

```powershell
.\build\t_caret_browser.exe .\examples\counter.tc
```

The public embedding API is [include/t_caret.h](include/t_caret.h). Ownership is explicit: token
lists, documents, programs, runtimes, and interpolation strings have matching free functions.

## Language example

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
        on click { count += 1; }
    }
}
```
