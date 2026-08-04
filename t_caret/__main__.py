"""Command-line entry point for the T_Caret browser."""

import argparse
from pathlib import Path

from .browser import run
from .document import ParseError, parse_document
from .script import ScriptError


def main() -> int:
    parser = argparse.ArgumentParser(prog="t-caret")
    parser.add_argument("document", nargs="?", type=Path, default=Path(__file__).parent.parent / "examples" / "vulkan_3d.tc")
    parser.add_argument("--hidden", action="store_true")
    parser.add_argument("--frames", type=int, default=0)
    args = parser.parse_args()
    try:
        document = parse_document(args.document.read_text(encoding="utf-8"))
        run(document, visible=not args.hidden, frame_limit=args.frames)
    except (OSError, ParseError, ScriptError) as error:
        location = f" at {error.line}:{error.column}" if hasattr(error, "line") else ""
        parser.exit(1, f"T_Caret error{location}: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
