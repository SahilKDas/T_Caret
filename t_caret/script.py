"""Parser and arbitrary-precision interpreter for embedded T_Caret scripts."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any

from .lexer import Token, TokenKind as K, tokenize


class ScriptError(Exception):
    def __init__(self, message: str, line: int = 0, column: int = 0):
        super().__init__(message)
        self.line = line
        self.column = column


@dataclass(slots=True)
class Expr:
    kind: str
    value: Any = None
    left: Expr | None = None
    right: Expr | None = None
    args: list[Expr] = field(default_factory=list)


@dataclass(slots=True)
class Stmt:
    kind: str
    name: str = ""
    value: Expr | None = None
    condition: Expr | None = None
    body: Stmt | None = None
    alternative: Stmt | None = None
    items: list[Stmt] = field(default_factory=list)


@dataclass(slots=True)
class Function:
    name: str
    parameters: list[str]
    body: Stmt


@dataclass(slots=True)
class Program:
    states: list[tuple[str, Expr]] = field(default_factory=list)
    functions: dict[str, Function] = field(default_factory=dict)


class _Parser:
    def __init__(self, source: str):
        self.tokens = tokenize(source)
        self.current = 0

    @property
    def token(self) -> Token:
        return self.tokens[self.current]

    def check(self, kind: K) -> bool:
        return self.token.kind is kind

    def take(self) -> Token:
        token = self.token
        if token.kind is not K.EOF:
            self.current += 1
        return token

    def accept(self, *kinds: K) -> Token | None:
        if self.token.kind in kinds:
            return self.take()
        return None

    def expect(self, kind: K, message: str) -> Token:
        if self.check(kind):
            return self.take()
        raise ScriptError(message, self.token.span.begin.line, self.token.span.begin.column)

    def skip_type(self) -> None:
        if not self.accept(K.COLON):
            return
        stops = {K.EQUAL, K.COMMA, K.RPAREN, K.LBRACE, K.SEMICOLON, K.EOF}
        while self.token.kind not in stops:
            self.take()

    def parse(self) -> Program:
        program = Program()
        while not self.check(K.EOF):
            if self.check(K.IDENTIFIER) and self.token.lexeme == "state":
                self.take()
                name = self.expect(K.IDENTIFIER, "expected state name").lexeme
                self.skip_type()
                self.expect(K.EQUAL, "expected '=' after state name")
                initial = self.expression()
                self.expect(K.SEMICOLON, "expected ';' after state")
                program.states.append((name, initial))
            elif self.accept(K.FN):
                function = self.function()
                if function.name in program.functions:
                    raise ScriptError(f"duplicate function '{function.name}'")
                program.functions[function.name] = function
            else:
                raise ScriptError("expected state or function declaration", self.token.span.begin.line, self.token.span.begin.column)
        return program

    def function(self) -> Function:
        name = self.expect(K.IDENTIFIER, "expected function name").lexeme
        self.expect(K.LPAREN, "expected '('")
        parameters: list[str] = []
        if not self.check(K.RPAREN):
            while True:
                parameters.append(self.expect(K.IDENTIFIER, "expected parameter name").lexeme)
                self.skip_type()
                if not self.accept(K.COMMA):
                    break
        self.expect(K.RPAREN, "expected ')'")
        if self.accept(K.ARROW):
            while not self.check(K.LBRACE) and not self.check(K.EOF):
                self.take()
        self.expect(K.LBRACE, "expected function body")
        return Function(name, parameters, self.block())

    def block(self) -> Stmt:
        items: list[Stmt] = []
        while not self.check(K.RBRACE) and not self.check(K.EOF):
            items.append(self.statement())
        self.expect(K.RBRACE, "expected '}'")
        return Stmt("block", items=items)

    def statement(self) -> Stmt:
        if self.accept(K.LBRACE):
            return self.block()
        if self.accept(K.LET, K.VAR):
            name = self.expect(K.IDENTIFIER, "expected variable name").lexeme
            self.skip_type()
            value = self.expression() if self.accept(K.EQUAL) else Expr("literal", 0)
            self.expect(K.SEMICOLON, "expected ';'")
            return Stmt("let", name=name, value=value)
        if self.accept(K.IF):
            self.expect(K.LPAREN, "expected '('")
            condition = self.expression()
            self.expect(K.RPAREN, "expected ')'")
            body = self.statement()
            alternative = self.statement() if self.accept(K.ELSE) else None
            return Stmt("if", condition=condition, body=body, alternative=alternative)
        if self.accept(K.WHILE):
            self.expect(K.LPAREN, "expected '('")
            condition = self.expression()
            self.expect(K.RPAREN, "expected ')'")
            return Stmt("while", condition=condition, body=self.statement())
        if self.accept(K.BREAK):
            self.expect(K.SEMICOLON, "expected ';'")
            return Stmt("break")
        if self.accept(K.CONTINUE):
            self.expect(K.SEMICOLON, "expected ';'")
            return Stmt("continue")
        if self.accept(K.RETURN):
            value = None if self.check(K.SEMICOLON) else self.expression()
            self.expect(K.SEMICOLON, "expected ';'")
            return Stmt("return", value=value)
        value = self.expression()
        self.expect(K.SEMICOLON, "expected ';'")
        return Stmt("expr", value=value)

    def expression(self) -> Expr:
        return self.assignment()

    def assignment(self) -> Expr:
        left = self.logic_or()
        operator = self.accept(K.EQUAL, K.PLUS_EQUAL, K.MINUS_EQUAL, K.STAR_EQUAL, K.SLASH_EQUAL, K.PERCENT_EQUAL)
        if operator:
            if left.kind != "variable":
                raise ScriptError("invalid assignment target", operator.span.begin.line, operator.span.begin.column)
            return Expr("assign", (left.value, operator.kind), right=self.assignment())
        return left

    def _binary(self, lower, operators: tuple[K, ...]) -> Expr:
        value = lower()
        while operator := self.accept(*operators):
            value = Expr("binary", operator.kind, value, lower())
        return value

    def logic_or(self) -> Expr: return self._binary(self.logic_and, (K.OR_OR,))
    def logic_and(self) -> Expr: return self._binary(self.equality, (K.AND_AND,))
    def equality(self) -> Expr: return self._binary(self.comparison, (K.EQUAL_EQUAL, K.BANG_EQUAL))
    def comparison(self) -> Expr: return self._binary(self.term, (K.LESS, K.LESS_EQUAL, K.GREATER, K.GREATER_EQUAL))
    def term(self) -> Expr: return self._binary(self.factor, (K.PLUS, K.MINUS))
    def factor(self) -> Expr: return self._binary(self.unary, (K.STAR, K.SLASH, K.PERCENT))

    def unary(self) -> Expr:
        if operator := self.accept(K.MINUS, K.PLUS, K.BANG):
            return Expr("unary", operator.kind, right=self.unary())
        return self.primary()

    def primary(self) -> Expr:
        if token := self.accept(K.INTEGER):
            return Expr("literal", int(token.lexeme.replace("_", "")))
        if self.accept(K.TRUE): return Expr("literal", 1)
        if self.accept(K.FALSE): return Expr("literal", 0)
        if token := self.accept(K.IDENTIFIER):
            if self.accept(K.LPAREN):
                args: list[Expr] = []
                if not self.check(K.RPAREN):
                    while True:
                        args.append(self.expression())
                        if not self.accept(K.COMMA): break
                self.expect(K.RPAREN, "expected ')' after arguments")
                return Expr("call", token.lexeme, args=args)
            return Expr("variable", token.lexeme)
        if self.accept(K.LPAREN):
            value = self.expression()
            self.expect(K.RPAREN, "expected ')'")
            return value
        raise ScriptError("expected expression", self.token.span.begin.line, self.token.span.begin.column)


def compile_script(source: str) -> Program:
    return _Parser(source).parse()


class _Flow(Exception):
    def __init__(self, kind: str, value: int = 0):
        self.kind, self.value = kind, value


class Runtime:
    def __init__(self, program: Program):
        self.program = program
        self.states: dict[str, int] = {}
        self.steps = 0
        for name, initial in program.states:
            self.states[name] = self._evaluate(initial, [])

    def value(self, name: str) -> str:
        return str(self.states.get(name, ""))

    def interpolate(self, text: str) -> str:
        output: list[str] = []
        offset = 0
        while offset < len(text):
            begin = text.find("{", offset)
            if begin < 0:
                output.append(text[offset:]); break
            end = text.find("}", begin + 1)
            if end < 0:
                output.append(text[offset:]); break
            output.extend((text[offset:begin], self.value(text[begin + 1:end])))
            offset = end + 1
        return "".join(output)

    def invoke(self, function: str) -> int:
        self.steps = 0
        return self._call(function, [], [])

    @staticmethod
    def _lookup(name: str, scopes: list[dict[str, int]], states: dict[str, int]) -> int:
        for scope in reversed(scopes):
            if name in scope: return scope[name]
        if name in states: return states[name]
        raise ScriptError(f"unknown variable '{name}'")

    def _assign(self, name: str, value: int, scopes: list[dict[str, int]]) -> int:
        for scope in reversed(scopes):
            if name in scope: scope[name] = value; return value
        if name in self.states: self.states[name] = value; return value
        raise ScriptError(f"unknown assignment target '{name}'")

    def _evaluate(self, expression: Expr, scopes: list[dict[str, int]]) -> int:
        self.steps += 1
        if self.steps > 10_000_000: raise ScriptError("execution limit exceeded")
        if expression.kind == "literal": return expression.value
        if expression.kind == "variable": return self._lookup(expression.value, scopes, self.states)
        if expression.kind == "call": return self._call(expression.value, [self._evaluate(a, scopes) for a in expression.args], scopes)
        if expression.kind == "unary":
            value = self._evaluate(expression.right, scopes)
            return -value if expression.value is K.MINUS else int(not value) if expression.value is K.BANG else value
        if expression.kind == "assign":
            name, operator = expression.value
            right = self._evaluate(expression.right, scopes)
            if operator is K.EQUAL: return self._assign(name, right, scopes)
            left = self._lookup(name, scopes, self.states)
            operations = {K.PLUS_EQUAL: lambda: left + right, K.MINUS_EQUAL: lambda: left - right,
                          K.STAR_EQUAL: lambda: left * right, K.SLASH_EQUAL: lambda: self._divide(left, right),
                          K.PERCENT_EQUAL: lambda: self._remainder(left, right)}
            return self._assign(name, operations[operator](), scopes)
        left = self._evaluate(expression.left, scopes)
        if expression.value is K.AND_AND and not left: return 0
        if expression.value is K.OR_OR and left: return 1
        right = self._evaluate(expression.right, scopes)
        operations = {K.PLUS: lambda: left + right, K.MINUS: lambda: left - right,
                      K.STAR: lambda: left * right, K.SLASH: lambda: self._divide(left, right),
                      K.PERCENT: lambda: self._remainder(left, right), K.EQUAL_EQUAL: lambda: int(left == right),
                      K.BANG_EQUAL: lambda: int(left != right), K.LESS: lambda: int(left < right),
                      K.LESS_EQUAL: lambda: int(left <= right), K.GREATER: lambda: int(left > right),
                      K.GREATER_EQUAL: lambda: int(left >= right), K.AND_AND: lambda: int(bool(right)),
                      K.OR_OR: lambda: int(bool(right))}
        return operations[expression.value]()

    @staticmethod
    def _divide(left: int, right: int) -> int:
        if not right: raise ScriptError("division by zero")
        return abs(left) // abs(right) * (-1 if (left < 0) != (right < 0) else 1)

    @classmethod
    def _remainder(cls, left: int, right: int) -> int:
        return left - cls._divide(left, right) * right

    def _call(self, name: str, arguments: list[int], parent_scopes: list[dict[str, int]]) -> int:
        function = self.program.functions.get(name)
        if function is None: raise ScriptError(f"unknown function '{name}'")
        if len(arguments) != len(function.parameters): raise ScriptError(f"wrong argument count for '{name}'")
        scopes = parent_scopes + [dict(zip(function.parameters, arguments))]
        try: self._execute(function.body, scopes)
        except _Flow as flow:
            if flow.kind == "return": return flow.value
            raise ScriptError(f"'{flow.kind}' outside loop")
        return 0

    def _execute(self, statement: Stmt, scopes: list[dict[str, int]]) -> None:
        if statement.kind == "block":
            scopes.append({})
            try:
                for item in statement.items: self._execute(item, scopes)
            finally: scopes.pop()
        elif statement.kind == "let": scopes[-1][statement.name] = self._evaluate(statement.value, scopes)
        elif statement.kind == "expr": self._evaluate(statement.value, scopes)
        elif statement.kind == "if":
            branch = statement.body if self._evaluate(statement.condition, scopes) else statement.alternative
            if branch: self._execute(branch, scopes)
        elif statement.kind == "while":
            while self._evaluate(statement.condition, scopes):
                try: self._execute(statement.body, scopes)
                except _Flow as flow:
                    if flow.kind == "break": break
                    if flow.kind == "continue": continue
                    raise
        elif statement.kind in {"break", "continue"}: raise _Flow(statement.kind)
        elif statement.kind == "return": raise _Flow("return", self._evaluate(statement.value, scopes) if statement.value else 0)
