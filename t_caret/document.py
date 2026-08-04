"""Typed parser for declarative T_Caret application documents."""

from __future__ import annotations

import ast
from dataclasses import dataclass, field

from .lexer import Token, TokenKind as K, tokenize
from .script import Program, ScriptError, compile_script


class ParseError(Exception):
    def __init__(self, message: str, line: int = 0, column: int = 0):
        super().__init__(message)
        self.line, self.column = line, column


@dataclass(slots=True)
class Color:
    red: float = 0.0; green: float = 0.0; blue: float = 0.0; alpha: float = 1.0


@dataclass(slots=True)
class Rect:
    x: float = 0.0; y: float = 0.0; width: float = 0.0; height: float = 0.0


@dataclass(slots=True)
class Vec3:
    x: float = 0.0; y: float = 0.0; z: float = 0.0


@dataclass(slots=True)
class Mesh3D:
    position: Vec3 = field(default_factory=Vec3)
    rotation_degrees: Vec3 = field(default_factory=Vec3)
    spin_degrees_per_second: Vec3 = field(default_factory=Vec3)
    scale: Vec3 = field(default_factory=lambda: Vec3(1, 1, 1))
    color: Color = field(default_factory=lambda: Color(.43, .36, .98, 1))


@dataclass(slots=True)
class Scene3D:
    camera: Vec3 = field(default_factory=lambda: Vec3(0, 1.5, 6))
    target: Vec3 = field(default_factory=Vec3)
    field_of_view_degrees: float = 55
    cubes: list[Mesh3D] = field(default_factory=list)


@dataclass(slots=True)
class Font:
    name: str; family: str = ""; source: str = ""; weight: int = 400; italic: bool = False


@dataclass(slots=True)
class Element:
    kind: str
    content: str = ""
    bounds: Rect = field(default_factory=Rect)
    background: Color = field(default_factory=lambda: Color(0, 0, 0, 0))
    foreground: Color = field(default_factory=lambda: Color(1, 1, 1, 1))
    font_size: float = 16
    font: str = ""
    on_click: str = ""
    children: list[Element] = field(default_factory=list)


@dataclass(slots=True)
class Document:
    title: str = "T_Caret"
    viewport_width: float = 960
    viewport_height: float = 600
    background: Color = field(default_factory=lambda: Color(.05, .07, .12, 1))
    scene3d: Scene3D | None = None
    fonts: list[Font] = field(default_factory=list)
    elements: list[Element] = field(default_factory=list)
    script: Program = field(default_factory=Program)


class _Parser:
    def __init__(self, source: str):
        self.source, self.tokens, self.current = source, tokenize(source), 0
        self.script_parts: list[str] = []
        self.click_count = 0

    @property
    def token(self) -> Token: return self.tokens[self.current]
    def check(self, kind: K) -> bool: return self.token.kind is kind
    def is_name(self, name: str) -> bool: return self.check(K.IDENTIFIER) and self.token.lexeme == name
    def take(self) -> Token:
        token = self.token
        if token.kind is not K.EOF: self.current += 1
        return token
    def accept(self, kind: K) -> Token | None: return self.take() if self.check(kind) else None
    def take_name(self, name: str) -> bool:
        if not self.is_name(name): return False
        self.take(); return True
    def expect(self, kind: K, message: str) -> Token:
        if self.check(kind): return self.take()
        raise ParseError(message, self.token.span.begin.line, self.token.span.begin.column)
    def expect_name(self, name: str) -> None:
        if not self.take_name(name): raise ParseError(f"expected {name}", self.token.span.begin.line, self.token.span.begin.column)
    def semicolon(self) -> None: self.expect(K.SEMICOLON, "expected ';'")
    def string(self) -> str:
        token = self.expect(K.STRING, "expected string")
        try: return ast.literal_eval(token.lexeme)
        except (ValueError, SyntaxError) as exc: raise ParseError("invalid string", token.span.begin.line, token.span.begin.column) from exc
    def number(self) -> float:
        sign = -1 if self.accept(K.MINUS) else 1
        if self.token.kind not in {K.INTEGER, K.FLOAT}: raise ParseError("expected number", self.token.span.begin.line, self.token.span.begin.column)
        return sign * float(self.take().lexeme.replace("_", ""))
    def color(self) -> Color:
        text = self.string()
        if len(text) not in {7, 9} or not text.startswith("#"): raise ParseError("expected #RRGGBB or #RRGGBBAA")
        try: channels = [int(text[n:n + 2], 16) / 255 for n in range(1, len(text), 2)]
        except ValueError as exc: raise ParseError("invalid color") from exc
        if len(channels) == 3: channels.append(1)
        return Color(*channels)
    def vector(self) -> Vec3:
        self.expect(K.LBRACKET, "expected '['"); values = [self.number()]
        for _ in range(2): self.expect(K.COMMA, "expected ','"); values.append(self.number())
        self.expect(K.RBRACKET, "expected ']'"); return Vec3(*values)
    def pair(self) -> tuple[float, float]:
        self.expect(K.LBRACKET, "expected '['"); x = self.number(); self.expect(K.COMMA, "expected ','"); y = self.number(); self.expect(K.RBRACKET, "expected ']'"); return x, y
    def rectangle(self) -> Rect:
        self.expect(K.LBRACKET, "expected '['"); values = [self.number()]
        for _ in range(3): self.expect(K.COMMA, "expected ','"); values.append(self.number())
        self.expect(K.RBRACKET, "expected ']'"); return Rect(*values)

    def script_declaration(self) -> None:
        start = self.token.span.begin.offset
        depth = 0; saw_brace = False
        while not self.check(K.EOF):
            token = self.take()
            if token.kind is K.LBRACE: depth += 1; saw_brace = True
            elif token.kind is K.RBRACE:
                depth -= 1
                if saw_brace and depth == 0:
                    self.script_parts.append(self.source[start:token.span.end.offset]); return
            elif not saw_brace and token.kind is K.SEMICOLON:
                self.script_parts.append(self.source[start:token.span.end.offset]); return
        raise ParseError("unterminated script declaration")

    def click_handler(self) -> str:
        opening = self.expect(K.LBRACE, "expected click handler body")
        start, depth = opening.span.end.offset, 1
        closing = opening
        while depth and not self.check(K.EOF):
            closing = self.take()
            if closing.kind is K.LBRACE: depth += 1
            elif closing.kind is K.RBRACE: depth -= 1
        if depth: raise ParseError("unterminated click handler")
        name = f"__click_{self.click_count}"; self.click_count += 1
        self.script_parts.append(f"fn {name}() {{ {self.source[start:closing.span.begin.offset]} }}")
        return name

    def element(self, kind: str) -> Element:
        element = Element(kind, self.string() if kind != "panel" else "")
        self.expect(K.LBRACE, "expected '{'")
        while not self.check(K.RBRACE) and not self.check(K.EOF):
            if self.take_name("bounds"): self.expect(K.COLON, "expected ':'"); element.bounds = self.rectangle(); self.semicolon()
            elif self.take_name("position"): self.expect(K.COLON, "expected ':'"); element.bounds.x, element.bounds.y = self.pair(); self.semicolon()
            elif self.take_name("background"): self.expect(K.COLON, "expected ':'"); element.background = self.color(); self.semicolon()
            elif self.take_name("color"): self.expect(K.COLON, "expected ':'"); element.foreground = self.color(); self.semicolon()
            elif self.take_name("size"): self.expect(K.COLON, "expected ':'"); element.font_size = self.number(); self.semicolon()
            elif self.take_name("font"): self.expect(K.COLON, "expected ':'"); element.font = self.string(); self.semicolon()
            elif self.take_name("on"): self.expect_name("click"); element.on_click = self.click_handler()
            elif self.take_name("panel"): element.children.append(self.element("panel"))
            elif self.take_name("text"): element.children.append(self.element("text"))
            elif self.take_name("button"): element.children.append(self.element("button"))
            else: raise ParseError("unknown element property", self.token.span.begin.line, self.token.span.begin.column)
        self.expect(K.RBRACE, "expected '}'"); return element

    def font(self) -> Font:
        font = Font(self.string()); self.expect(K.LBRACE, "expected '{'")
        while not self.check(K.RBRACE) and not self.check(K.EOF):
            if self.take_name("family"): self.expect(K.COLON, "expected ':'"); font.family = self.string(); self.semicolon()
            elif self.take_name("source"): self.expect(K.COLON, "expected ':'"); font.source = self.string(); self.semicolon()
            elif self.take_name("weight"): self.expect(K.COLON, "expected ':'"); font.weight = int(self.number()); self.semicolon()
            elif self.take_name("italic"):
                self.expect(K.COLON, "expected ':'")
                if self.accept(K.TRUE): font.italic = True
                elif self.accept(K.FALSE): font.italic = False
                else: raise ParseError("expected boolean")
                self.semicolon()
            else: raise ParseError("unknown font property", self.token.span.begin.line, self.token.span.begin.column)
        self.expect(K.RBRACE, "expected '}'"); return font

    def cube(self) -> Mesh3D:
        cube = Mesh3D(); self.expect(K.LBRACE, "expected '{'")
        while not self.check(K.RBRACE) and not self.check(K.EOF):
            if self.take_name("position"): self.expect(K.COLON, "expected ':'"); cube.position = self.vector(); self.semicolon()
            elif self.take_name("rotation"): self.expect(K.COLON, "expected ':'"); cube.rotation_degrees = self.vector(); self.semicolon()
            elif self.take_name("spin"): self.expect(K.COLON, "expected ':'"); cube.spin_degrees_per_second = self.vector(); self.semicolon()
            elif self.take_name("scale"): self.expect(K.COLON, "expected ':'"); cube.scale = self.vector(); self.semicolon()
            elif self.take_name("color"): self.expect(K.COLON, "expected ':'"); cube.color = self.color(); self.semicolon()
            else: raise ParseError("unknown cube property", self.token.span.begin.line, self.token.span.begin.column)
        self.expect(K.RBRACE, "expected '}'"); return cube

    def scene(self) -> Scene3D:
        scene = Scene3D(); self.expect(K.LBRACE, "expected '{'")
        while not self.check(K.RBRACE) and not self.check(K.EOF):
            if self.take_name("camera"): self.expect(K.COLON, "expected ':'"); scene.camera = self.vector(); self.semicolon()
            elif self.take_name("target"): self.expect(K.COLON, "expected ':'"); scene.target = self.vector(); self.semicolon()
            elif self.take_name("fov"): self.expect(K.COLON, "expected ':'"); scene.field_of_view_degrees = self.number(); self.semicolon()
            elif self.take_name("cube"): scene.cubes.append(self.cube())
            else: raise ParseError("unknown scene3d property", self.token.span.begin.line, self.token.span.begin.column)
        self.expect(K.RBRACE, "expected '}'"); return scene

    def parse(self) -> Document:
        self.expect_name("app"); document = Document(title=self.string()); self.expect(K.LBRACE, "expected '{'")
        while not self.check(K.RBRACE) and not self.check(K.EOF):
            if self.is_name("state") or self.check(K.FN): self.script_declaration()
            elif self.take_name("viewport"): self.expect(K.COLON, "expected ':'"); document.viewport_width, document.viewport_height = self.pair(); self.semicolon()
            elif self.take_name("background"): self.expect(K.COLON, "expected ':'"); document.background = self.color(); self.semicolon()
            elif self.take_name("font"): document.fonts.append(self.font())
            elif self.take_name("scene3d"): document.scene3d = self.scene()
            elif self.take_name("panel"): document.elements.append(self.element("panel"))
            elif self.take_name("text"): document.elements.append(self.element("text"))
            elif self.take_name("button"): document.elements.append(self.element("button"))
            else: raise ParseError("unknown app item", self.token.span.begin.line, self.token.span.begin.column)
        self.expect(K.RBRACE, "expected final '}'")
        try: document.script = compile_script("\n".join(self.script_parts))
        except ScriptError as exc: raise ParseError(str(exc), exc.line, exc.column) from exc
        return document


def parse_document(source: str) -> Document:
    return _Parser(source).parse()
