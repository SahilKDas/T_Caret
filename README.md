# T_Caret — Python edition

T_Caret (`.tc`) is an experimental application language with a native desktop renderer. This branch
is a complete Python 3.11 port of the lexer, typed document parser, scripting runtime, reactive UI,
interactive buttons, fonts, and animated 3D cube renderer. It uses only the Python standard library.

The repository is licensed under the GNU Lesser General Public License, version 2.1.

## Features

- Nested panels, text, buttons, colors, fonts, and absolute positioning
- Native Tk UI rendering with animated, perspective-projected, lit 3D cubes
- Interactive buttons and reactive `{name}` text bindings
- Functions, parameters, recursion, local variables, `if`/`else`, `while`, `break`, `continue`,
  returns, expressions, and mutable assignment
- Arbitrary-precision integers through Python's built-in unbounded `int`
- No downloaded dependencies, compiler, binary assets, or build directory
- A complete source and test footprint far below 0.1 GB

## Run and test

No installation is required:

```powershell
python -m t_caret .\examples\counter.tc
python -m unittest discover -s tests -v
```

The package can also be installed locally to expose the `t-caret` command:

```powershell
python -m pip install .
t-caret .\examples\vulkan_3d.tc
```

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

The entry point is `t_caret.__main__`; the reusable APIs are exported from `t_caret`.
