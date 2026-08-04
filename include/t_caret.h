#ifndef T_CARET_H
#define T_CARET_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum tc_token_kind {
    TC_EOF, TC_INVALID, TC_IDENTIFIER, TC_INTEGER, TC_FLOAT, TC_STRING, TC_CHARACTER,
    TC_KW_AS, TC_KW_ASYNC, TC_KW_AWAIT, TC_KW_BOOL, TC_KW_BREAK, TC_KW_CASE,
    TC_KW_CHAR, TC_KW_CLASS, TC_KW_CONST, TC_KW_CONTINUE, TC_KW_ELSE, TC_KW_ENUM,
    TC_KW_F32, TC_KW_F64, TC_KW_FALSE, TC_KW_FN, TC_KW_FOR, TC_KW_I8, TC_KW_I16,
    TC_KW_I32, TC_KW_I64, TC_KW_IF, TC_KW_IMPL, TC_KW_IMPORT, TC_KW_IN,
    TC_KW_INTERFACE, TC_KW_LET, TC_KW_MATCH, TC_KW_MODULE, TC_KW_MUT, TC_KW_NULL,
    TC_KW_PRIVATE, TC_KW_PROTECTED, TC_KW_PUBLIC, TC_KW_REF, TC_KW_RETURN, TC_KW_SAFE,
    TC_KW_SELF, TC_KW_SHARED, TC_KW_STATIC, TC_KW_STRING_TYPE, TC_KW_STRUCT,
    TC_KW_TRAIT, TC_KW_TRUE, TC_KW_U8, TC_KW_U16, TC_KW_U32, TC_KW_U64,
    TC_KW_UNIQUE, TC_KW_UNSAFE, TC_KW_VAR, TC_KW_VOID, TC_KW_WHILE,
    TC_LPAREN, TC_RPAREN, TC_LBRACE, TC_RBRACE, TC_LBRACKET, TC_RBRACKET,
    TC_COMMA, TC_DOT, TC_COLON, TC_SEMICOLON, TC_QUESTION, TC_AT,
    TC_PLUS, TC_MINUS, TC_STAR, TC_SLASH, TC_PERCENT, TC_AMPERSAND, TC_PIPE,
    TC_CARET, TC_TILDE, TC_BANG, TC_EQUAL, TC_LESS, TC_GREATER, TC_PLUS_EQUAL,
    TC_MINUS_EQUAL, TC_STAR_EQUAL, TC_SLASH_EQUAL, TC_PERCENT_EQUAL,
    TC_AMPERSAND_EQUAL, TC_PIPE_EQUAL, TC_CARET_EQUAL, TC_EQUAL_EQUAL,
    TC_BANG_EQUAL, TC_LESS_EQUAL, TC_GREATER_EQUAL, TC_AND_AND, TC_OR_OR,
    TC_ARROW, TC_FAT_ARROW, TC_COLON_COLON, TC_QUESTION_QUESTION, TC_QUESTION_DOT,
    TC_SHIFT_LEFT, TC_SHIFT_RIGHT
} tc_token_kind;

typedef struct tc_position { size_t offset, line, column; } tc_position;
typedef struct tc_span { tc_position begin, end; } tc_span;
typedef struct tc_token { tc_token_kind kind; char *lexeme; tc_span span; } tc_token;
typedef struct tc_tokens { tc_token *items; size_t count; } tc_tokens;

tc_tokens tc_tokenize(const char *source);
void tc_tokens_free(tc_tokens *tokens);
const char *tc_token_kind_name(tc_token_kind kind);

typedef struct tc_color { float red, green, blue, alpha; } tc_color;
typedef struct tc_rect { float x, y, width, height; } tc_rect;
typedef struct tc_vec3 { float x, y, z; } tc_vec3;
typedef struct tc_mesh3d {
    tc_vec3 position, rotation_degrees, spin_degrees_per_second, scale;
    tc_color color;
} tc_mesh3d;
typedef struct tc_scene3d {
    tc_vec3 camera, target;
    float field_of_view_degrees;
    tc_mesh3d *cubes;
    size_t cube_count;
} tc_scene3d;
typedef struct tc_font {
    char *name, *family, *source;
    int weight, italic;
} tc_font;
typedef enum tc_element_kind { TC_PANEL, TC_TEXT, TC_BUTTON } tc_element_kind;
typedef struct tc_element {
    tc_element_kind kind;
    char *content, *font, *on_click;
    tc_rect bounds;
    tc_color background, foreground;
    float font_size;
    struct tc_element *children;
    size_t child_count;
} tc_element;

typedef struct tc_script_program tc_script_program;
typedef struct tc_script_runtime tc_script_runtime;

typedef struct tc_document {
    char *title;
    float viewport_width, viewport_height;
    tc_color background;
    tc_scene3d *scene3d;
    tc_font *fonts;
    size_t font_count;
    tc_element *elements;
    size_t element_count;
    tc_script_program *script;
} tc_document;

typedef struct tc_error { char message[256]; size_t line, column; } tc_error;

tc_script_program *tc_compile_script(const char *source, tc_error *error);
void tc_script_program_free(tc_script_program *program);
tc_script_runtime *tc_script_runtime_create(const tc_script_program *program);
void tc_script_runtime_free(tc_script_runtime *runtime);
int tc_script_invoke(tc_script_runtime *runtime, const char *function, tc_error *error);
char *tc_script_interpolate(const tc_script_runtime *runtime, const char *text);
const char *tc_script_value(const tc_script_runtime *runtime, const char *name);

int tc_parse_document(const char *source, tc_document *document, tc_error *error);
void tc_document_free(tc_document *document);

typedef struct tc_browser_options { int visible; size_t frame_limit; } tc_browser_options;
int tc_browser_run(tc_document *document, const tc_browser_options *options, tc_error *error);

#ifdef __cplusplus
}
#endif
#endif
