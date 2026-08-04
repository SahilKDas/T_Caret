"""Position-preserving lexer for the T_Caret language."""

from dataclasses import dataclass
from enum import Enum, auto


class TokenKind(Enum):
    EOF = auto(); INVALID = auto(); IDENTIFIER = auto(); INTEGER = auto(); FLOAT = auto()
    STRING = auto(); CHARACTER = auto()
    AS = auto(); ASYNC = auto(); AWAIT = auto(); BOOL = auto(); BREAK = auto(); CASE = auto()
    CHAR = auto(); CLASS = auto(); CONST = auto(); CONTINUE = auto(); ELSE = auto(); ENUM = auto()
    F32 = auto(); F64 = auto(); FALSE = auto(); FN = auto(); FOR = auto(); I8 = auto()
    I16 = auto(); I32 = auto(); I64 = auto(); IF = auto(); IMPL = auto(); IMPORT = auto()
    IN = auto(); INTERFACE = auto(); LET = auto(); MATCH = auto(); MODULE = auto(); MUT = auto()
    NULL = auto(); PRIVATE = auto(); PROTECTED = auto(); PUBLIC = auto(); REF = auto()
    RETURN = auto(); SAFE = auto(); SELF = auto(); SHARED = auto(); STATIC = auto()
    STRING_TYPE = auto(); STRUCT = auto(); TRAIT = auto(); TRUE = auto(); U8 = auto()
    U16 = auto(); U32 = auto(); U64 = auto(); UNIQUE = auto(); UNSAFE = auto(); VAR = auto()
    VOID = auto(); WHILE = auto()
    LPAREN = auto(); RPAREN = auto(); LBRACE = auto(); RBRACE = auto(); LBRACKET = auto()
    RBRACKET = auto(); COMMA = auto(); DOT = auto(); COLON = auto(); SEMICOLON = auto()
    QUESTION = auto(); AT = auto(); PLUS = auto(); MINUS = auto(); STAR = auto()
    SLASH = auto(); PERCENT = auto(); AMPERSAND = auto(); PIPE = auto(); CARET = auto()
    TILDE = auto(); BANG = auto(); EQUAL = auto(); LESS = auto(); GREATER = auto()
    PLUS_EQUAL = auto(); MINUS_EQUAL = auto(); STAR_EQUAL = auto(); SLASH_EQUAL = auto()
    PERCENT_EQUAL = auto(); AMPERSAND_EQUAL = auto(); PIPE_EQUAL = auto()
    CARET_EQUAL = auto(); EQUAL_EQUAL = auto(); BANG_EQUAL = auto(); LESS_EQUAL = auto()
    GREATER_EQUAL = auto(); AND_AND = auto(); OR_OR = auto(); ARROW = auto()
    FAT_ARROW = auto(); COLON_COLON = auto(); QUESTION_QUESTION = auto()
    QUESTION_DOT = auto(); SHIFT_LEFT = auto(); SHIFT_RIGHT = auto()


KEYWORDS = {name: getattr(TokenKind, "STRING_TYPE" if name == "string" else name.upper()) for name in (
    "as async await bool break case char class const continue else enum f32 f64 false fn for i8 i16 i32 i64 if impl import in interface let match module mut null private protected public ref return safe self shared static string struct trait true u8 u16 u32 u64 unique unsafe var void while"
).split()}

OPERATORS = {
    "(": TokenKind.LPAREN, ")": TokenKind.RPAREN, "{": TokenKind.LBRACE,
    "}": TokenKind.RBRACE, "[": TokenKind.LBRACKET, "]": TokenKind.RBRACKET,
    ",": TokenKind.COMMA, ".": TokenKind.DOT, ":": TokenKind.COLON,
    ";": TokenKind.SEMICOLON, "?": TokenKind.QUESTION, "@": TokenKind.AT,
    "+": TokenKind.PLUS, "-": TokenKind.MINUS, "*": TokenKind.STAR,
    "/": TokenKind.SLASH, "%": TokenKind.PERCENT, "&": TokenKind.AMPERSAND,
    "|": TokenKind.PIPE, "^": TokenKind.CARET, "~": TokenKind.TILDE,
    "!": TokenKind.BANG, "=": TokenKind.EQUAL, "<": TokenKind.LESS,
    ">": TokenKind.GREATER, "+=": TokenKind.PLUS_EQUAL, "-=": TokenKind.MINUS_EQUAL,
    "*=": TokenKind.STAR_EQUAL, "/=": TokenKind.SLASH_EQUAL, "%=": TokenKind.PERCENT_EQUAL,
    "&=": TokenKind.AMPERSAND_EQUAL, "|=": TokenKind.PIPE_EQUAL,
    "^=": TokenKind.CARET_EQUAL, "==": TokenKind.EQUAL_EQUAL, "!=": TokenKind.BANG_EQUAL,
    "<=": TokenKind.LESS_EQUAL, ">=": TokenKind.GREATER_EQUAL, "&&": TokenKind.AND_AND,
    "||": TokenKind.OR_OR, "->": TokenKind.ARROW, "=>": TokenKind.FAT_ARROW,
    "::": TokenKind.COLON_COLON, "??": TokenKind.QUESTION_QUESTION,
    "?.": TokenKind.QUESTION_DOT, "<<": TokenKind.SHIFT_LEFT, ">>": TokenKind.SHIFT_RIGHT,
}


@dataclass(frozen=True, slots=True)
class Position:
    offset: int
    line: int
    column: int


@dataclass(frozen=True, slots=True)
class Span:
    begin: Position
    end: Position


@dataclass(frozen=True, slots=True)
class Token:
    kind: TokenKind
    lexeme: str
    span: Span


def tokenize(source: str) -> list[Token]:
    tokens: list[Token] = []
    offset = 0
    line = column = 1

    def position() -> Position:
        return Position(offset, line, column)

    def advance() -> str:
        nonlocal offset, line, column
        char = source[offset]
        offset += 1
        if char == "\n":
            line += 1
            column = 1
        else:
            column += 1
        return char

    def emit(kind: TokenKind, start: Position) -> None:
        tokens.append(Token(kind, source[start.offset:offset], Span(start, position())))

    while offset < len(source):
        if source[offset].isspace():
            advance()
            continue
        start = position()
        char = advance()
        if char.isascii() and (char.isalpha() or char == "_"):
            while offset < len(source) and source[offset].isascii() and (source[offset].isalnum() or source[offset] == "_"):
                advance()
            text = source[start.offset:offset]
            emit(KEYWORDS.get(text, TokenKind.IDENTIFIER), start)
        elif char.isdigit():
            while offset < len(source) and (source[offset].isdigit() or source[offset] == "_"):
                advance()
            floating = False
            if offset + 1 < len(source) and source[offset] == "." and source[offset + 1].isdigit():
                floating = True; advance()
                while offset < len(source) and (source[offset].isdigit() or source[offset] == "_"): advance()
            if offset < len(source) and source[offset] in "eE":
                floating = True; advance()
                if offset < len(source) and source[offset] in "+-": advance()
                while offset < len(source) and (source[offset].isdigit() or source[offset] == "_"): advance()
            emit(TokenKind.FLOAT if floating else TokenKind.INTEGER, start)
        elif char in "\"'":
            quote = char
            valid = True
            while offset < len(source) and source[offset] != quote:
                if source[offset] == "\n": valid = False; advance(); break
                if source[offset] == "\\": advance()
                if offset < len(source): advance()
            if offset < len(source) and source[offset] == quote: advance()
            else: valid = False
            emit((TokenKind.STRING if quote == '"' else TokenKind.CHARACTER) if valid else TokenKind.INVALID, start)
        elif char == "/" and offset < len(source) and source[offset] == "/":
            advance()
            while offset < len(source) and source[offset] != "\n": advance()
        elif char == "/" and offset < len(source) and source[offset] == "*":
            advance(); depth = 1
            while offset < len(source) and depth:
                if source.startswith("/*", offset): advance(); advance(); depth += 1
                elif source.startswith("*/", offset): advance(); advance(); depth -= 1
                else: advance()
            if depth: emit(TokenKind.INVALID, start)
        else:
            pair = char + source[offset] if offset < len(source) else ""
            if pair in OPERATORS: advance(); emit(OPERATORS[pair], start)
            else: emit(OPERATORS.get(char, TokenKind.INVALID), start)
    end = position()
    tokens.append(Token(TokenKind.EOF, "", Span(end, end)))
    return tokens
