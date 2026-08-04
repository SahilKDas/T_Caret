from pathlib import Path
import unittest

from t_caret import Runtime, TokenKind, compile_script, parse_document, tokenize


class LexerTests(unittest.TestCase):
    def test_language_tokens_and_nested_comments(self):
        tokens = tokenize("safe fn add(lhs: i32, rhs: i32) -> i32 { /* outer /* inner */ */ return lhs + rhs; }")
        self.assertEqual([token.kind for token in tokens], [
            TokenKind.SAFE, TokenKind.FN, TokenKind.IDENTIFIER, TokenKind.LPAREN,
            TokenKind.IDENTIFIER, TokenKind.COLON, TokenKind.I32, TokenKind.COMMA,
            TokenKind.IDENTIFIER, TokenKind.COLON, TokenKind.I32, TokenKind.RPAREN,
            TokenKind.ARROW, TokenKind.I32, TokenKind.LBRACE, TokenKind.RETURN,
            TokenKind.IDENTIFIER, TokenKind.PLUS, TokenKind.IDENTIFIER,
            TokenKind.SEMICOLON, TokenKind.RBRACE, TokenKind.EOF,
        ])

    def test_literals(self):
        self.assertEqual([token.kind for token in tokenize('3.5e+2 "caret" \'T\'')],
                         [TokenKind.FLOAT, TokenKind.STRING, TokenKind.CHARACTER, TokenKind.EOF])


class ScriptTests(unittest.TestCase):
    SOURCE = """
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
    while (index < 5) { count += 1; index += 1; }
    answer = factorial(5);
    huge *= huge;
    quotient = huge / 999999999999999999999999999999;
    remainder = huge % 999999999999999999999999999999;
}
"""

    def test_runtime_and_unbounded_integers(self):
        runtime = Runtime(compile_script(self.SOURCE))
        runtime.invoke("run")
        self.assertEqual(runtime.value("count"), "5")
        self.assertEqual(runtime.value("answer"), "120")
        self.assertEqual(runtime.value("huge"), "999999999999999999999999999998000000000000000000000000000001")
        self.assertEqual(runtime.value("quotient"), "999999999999999999999999999999")
        self.assertEqual(runtime.value("remainder"), "0")
        self.assertEqual(runtime.interpolate("count={count}, answer={answer}"), "count=5, answer=120")


class DocumentTests(unittest.TestCase):
    def test_typed_document_and_click_handler(self):
        document = parse_document('''
app "test" {
 state count: i32 = 0; fn bump() { count += 1; }
 font "body" { family: "Segoe UI"; weight: 500; italic: false; }
 viewport: [640, 480]; background: "#102030";
 panel { bounds: [10,20,300,200]; background: "#405060FF";
   text "hello" { position: [8,9]; size: 20; color: "#FFFFFF"; font: "body"; }
   button "increment" { bounds: [8,50,120,40]; background: "#4050A0"; on click { bump(); } }
 }
 scene3d { camera: [0,2,6]; target: [0,0,0]; fov: 60;
   cube { position: [-1,0,0]; rotation: [10,20,30]; spin: [0,30,0]; scale: [1,2,1]; color: "#8060FF"; }
 }
}''')
        self.assertEqual((document.title, document.viewport_width, len(document.elements)), ("test", 640, 1))
        self.assertEqual(document.elements[0].children[0].content, "hello")
        self.assertEqual(document.scene3d.cubes[0].position.x, -1)
        runtime = Runtime(document.script)
        runtime.invoke(document.elements[0].children[1].on_click)
        self.assertEqual(runtime.value("count"), "1")

    def test_all_examples_parse(self):
        for path in Path("examples").glob("*.tc"):
            with self.subTest(path=path):
                parse_document(path.read_text(encoding="utf-8"))


class BrowserTests(unittest.TestCase):
    def test_hidden_window(self):
        from t_caret.browser import run
        document = parse_document('app "smoke" { viewport: [320,200]; text "hello" { position: [10,10]; color: "#FFFFFF"; } }')
        run(document, visible=False, frame_limit=2)


if __name__ == "__main__":
    unittest.main()
