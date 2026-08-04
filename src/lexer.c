#include "t_caret.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct keyword { const char *text; tc_token_kind kind; } keyword;
static const keyword keywords[] = {
    {"as",TC_KW_AS},{"async",TC_KW_ASYNC},{"await",TC_KW_AWAIT},{"bool",TC_KW_BOOL},
    {"break",TC_KW_BREAK},{"case",TC_KW_CASE},{"char",TC_KW_CHAR},{"class",TC_KW_CLASS},
    {"const",TC_KW_CONST},{"continue",TC_KW_CONTINUE},{"else",TC_KW_ELSE},{"enum",TC_KW_ENUM},
    {"f32",TC_KW_F32},{"f64",TC_KW_F64},{"false",TC_KW_FALSE},{"fn",TC_KW_FN},
    {"for",TC_KW_FOR},{"i8",TC_KW_I8},{"i16",TC_KW_I16},{"i32",TC_KW_I32},
    {"i64",TC_KW_I64},{"if",TC_KW_IF},{"impl",TC_KW_IMPL},{"import",TC_KW_IMPORT},
    {"in",TC_KW_IN},{"interface",TC_KW_INTERFACE},{"let",TC_KW_LET},{"match",TC_KW_MATCH},
    {"module",TC_KW_MODULE},{"mut",TC_KW_MUT},{"null",TC_KW_NULL},{"private",TC_KW_PRIVATE},
    {"protected",TC_KW_PROTECTED},{"public",TC_KW_PUBLIC},{"ref",TC_KW_REF},
    {"return",TC_KW_RETURN},{"safe",TC_KW_SAFE},{"self",TC_KW_SELF},{"shared",TC_KW_SHARED},
    {"static",TC_KW_STATIC},{"string",TC_KW_STRING_TYPE},{"struct",TC_KW_STRUCT},
    {"trait",TC_KW_TRAIT},{"true",TC_KW_TRUE},{"u8",TC_KW_U8},{"u16",TC_KW_U16},
    {"u32",TC_KW_U32},{"u64",TC_KW_U64},{"unique",TC_KW_UNIQUE},{"unsafe",TC_KW_UNSAFE},
    {"var",TC_KW_VAR},{"void",TC_KW_VOID},{"while",TC_KW_WHILE}
};

typedef struct lexer {
    const char *source;
    size_t offset, line, column, start_offset;
    tc_position start;
    tc_token *items;
    size_t count, capacity;
} lexer;

static int alpha(char c) { return (c>='a'&&c<='z')||(c>='A'&&c<='Z'); }
static int digit(char c) { return c>='0'&&c<='9'; }
static int ident_start(char c) { return alpha(c)||c=='_'; }
static int ident_continue(char c) { return ident_start(c)||digit(c); }
static int at_end(const lexer *l) { return l->source[l->offset]=='\0'; }
static char peek(const lexer *l, size_t n) { return l->source[l->offset+n]; }
static tc_position position(const lexer *l) { tc_position p={l->offset,l->line,l->column}; return p; }
static char advance(lexer *l) {
    char c=l->source[l->offset++];
    if(c=='\n'){l->line++;l->column=1;}else l->column++;
    return c;
}
static int match(lexer *l,char c){if(at_end(l)||peek(l,0)!=c)return 0;advance(l);return 1;}
static char *copy_text(const char *s,size_t n){char *r=(char*)malloc(n+1);if(!r)return NULL;memcpy(r,s,n);r[n]='\0';return r;}
static void emit(lexer *l,tc_token_kind kind){
    if(l->count==l->capacity){size_t n=l->capacity?l->capacity*2:64;void *p=realloc(l->items,n*sizeof(*l->items));if(!p)return;l->items=(tc_token*)p;l->capacity=n;}
    tc_token *t=&l->items[l->count++];t->kind=kind;t->lexeme=copy_text(l->source+l->start_offset,l->offset-l->start_offset);t->span.begin=l->start;t->span.end=position(l);
}
static void identifier(lexer *l){
    while(ident_continue(peek(l,0)))advance(l);
    size_t n=l->offset-l->start_offset;tc_token_kind kind=TC_IDENTIFIER;
    for(size_t i=0;i<sizeof(keywords)/sizeof(keywords[0]);i++)if(strlen(keywords[i].text)==n&&!memcmp(l->source+l->start_offset,keywords[i].text,n)){kind=keywords[i].kind;break;}
    emit(l,kind);
}
static void number(lexer *l){
    while(digit(peek(l,0))||peek(l,0)=='_')advance(l);
    int floating=0;
    if(peek(l,0)=='.'&&digit(peek(l,1))){floating=1;advance(l);while(digit(peek(l,0))||peek(l,0)=='_')advance(l);}
    if(peek(l,0)=='e'||peek(l,0)=='E'){floating=1;advance(l);if(peek(l,0)=='+'||peek(l,0)=='-')advance(l);while(digit(peek(l,0))||peek(l,0)=='_')advance(l);}
    emit(l,floating?TC_FLOAT:TC_INTEGER);
}
static void quoted(lexer *l,char quote,tc_token_kind kind){
    int valid=1;
    while(!at_end(l)&&peek(l,0)!=quote){if(peek(l,0)=='\\'&&!at_end(l)){advance(l);if(!at_end(l))advance(l);}else if(peek(l,0)=='\n'){valid=0;advance(l);break;}else advance(l);}
    if(at_end(l)||peek(l,0)!=quote)valid=0;else advance(l);
    emit(l,valid?kind:TC_INVALID);
}
static void block_comment(lexer *l){
    int depth=1;
    while(!at_end(l)&&depth){if(peek(l,0)=='/'&&peek(l,1)=='*'){advance(l);advance(l);depth++;}else if(peek(l,0)=='*'&&peek(l,1)=='/'){advance(l);advance(l);depth--;}else advance(l);}
    if(depth)emit(l,TC_INVALID);
}
static void scan(lexer *l){
    char c=advance(l);if(ident_start(c)){identifier(l);return;}if(digit(c)){number(l);return;}
#define ONE(ch,k) case ch:emit(l,k);break
#define TWO(ch,a,b) case ch:emit(l,match(l,'=')?b:a);break
    switch(c){
    ONE('(',TC_LPAREN);ONE(')',TC_RPAREN);ONE('{',TC_LBRACE);ONE('}',TC_RBRACE);
    ONE('[',TC_LBRACKET);ONE(']',TC_RBRACKET);ONE(',',TC_COMMA);ONE('.',TC_DOT);
    ONE(';',TC_SEMICOLON);ONE('@',TC_AT);ONE('~',TC_TILDE);
    case '"':quoted(l,'"',TC_STRING);break;case '\'':quoted(l,'\'',TC_CHARACTER);break;
    case ':':emit(l,match(l,':')?TC_COLON_COLON:TC_COLON);break;
    case '+':emit(l,match(l,'=')?TC_PLUS_EQUAL:TC_PLUS);break;
    case '-':emit(l,match(l,'>')?TC_ARROW:match(l,'=')?TC_MINUS_EQUAL:TC_MINUS);break;
    case '*':emit(l,match(l,'=')?TC_STAR_EQUAL:TC_STAR);break;
    case '/':if(match(l,'/')){while(!at_end(l)&&peek(l,0)!='\n')advance(l);}else if(match(l,'*'))block_comment(l);else emit(l,match(l,'=')?TC_SLASH_EQUAL:TC_SLASH);break;
    case '%':emit(l,match(l,'=')?TC_PERCENT_EQUAL:TC_PERCENT);break;
    case '&':emit(l,match(l,'&')?TC_AND_AND:match(l,'=')?TC_AMPERSAND_EQUAL:TC_AMPERSAND);break;
    case '|':emit(l,match(l,'|')?TC_OR_OR:match(l,'=')?TC_PIPE_EQUAL:TC_PIPE);break;
    case '^':emit(l,match(l,'=')?TC_CARET_EQUAL:TC_CARET);break;
    case '!':emit(l,match(l,'=')?TC_BANG_EQUAL:TC_BANG);break;
    case '=':emit(l,match(l,'=')?TC_EQUAL_EQUAL:match(l,'>')?TC_FAT_ARROW:TC_EQUAL);break;
    case '<':emit(l,match(l,'=')?TC_LESS_EQUAL:match(l,'<')?TC_SHIFT_LEFT:TC_LESS);break;
    case '>':emit(l,match(l,'=')?TC_GREATER_EQUAL:match(l,'>')?TC_SHIFT_RIGHT:TC_GREATER);break;
    case '?':emit(l,match(l,'?')?TC_QUESTION_QUESTION:match(l,'.')?TC_QUESTION_DOT:TC_QUESTION);break;
    default:emit(l,TC_INVALID);break;
    }
#undef ONE
#undef TWO
}

tc_tokens tc_tokenize(const char *source){
    lexer l={0};l.source=source?source:"";l.line=1;l.column=1;
    while(!at_end(&l)){
        while(peek(&l,0)==' '||peek(&l,0)=='\t'||peek(&l,0)=='\r'||peek(&l,0)=='\n')advance(&l);
        if(at_end(&l))break;
        l.start=position(&l);l.start_offset=l.offset;scan(&l);
    }
    l.start=position(&l);l.start_offset=l.offset;emit(&l,TC_EOF);tc_tokens r={l.items,l.count};return r;
}
void tc_tokens_free(tc_tokens *tokens){if(!tokens)return;for(size_t i=0;i<tokens->count;i++)free(tokens->items[i].lexeme);free(tokens->items);tokens->items=NULL;tokens->count=0;}

const char *tc_token_kind_name(tc_token_kind kind){
    static const char *names[]={
        "eof","invalid","identifier","integer","float","string","character","as","async","await","bool","break","case","char","class","const","continue","else","enum","f32","f64","false","fn","for","i8","i16","i32","i64","if","impl","import","in","interface","let","match","module","mut","null","private","protected","public","ref","return","safe","self","shared","static","string","struct","trait","true","u8","u16","u32","u64","unique","unsafe","var","void","while","(",")","{","}","[","]",",",".",":",";","?","@","+","-","*","/","%","&","|","^","~","!","=","<",">","+=","-=","*=","/=","%=","&=","|=","^=","==","!=","<=",">=","&&","||","->","=>","::","??","?.","<<",">>"
    };
    return (size_t)kind<sizeof(names)/sizeof(names[0])?names[kind]:"unknown";
}
