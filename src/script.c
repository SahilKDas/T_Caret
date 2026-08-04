#include "t_caret.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupstr(const char *s){size_t n=strlen(s);char *r=(char*)malloc(n+1);if(r)memcpy(r,s,n+1);return r;}
static char *dupn(const char *s,size_t n){char *r=(char*)malloc(n+1);if(r){memcpy(r,s,n);r[n]=0;}return r;}
static void set_error(tc_error *e,const tc_token *t,const char *message){if(!e)return;snprintf(e->message,sizeof(e->message),"%s",message);e->line=t?t->span.begin.line:0;e->column=t?t->span.begin.column:0;}

/* Signed arbitrary-precision decimal arithmetic. Values are always canonical. */
static const char *digits_of(const char *a){return a[0]=='-'?a+1:a;}
static int negative(const char *a){return a[0]=='-'&&strcmp(a,"0");}
static char *canonical(const char *text){
    int neg=*text=='-';if(*text=='+'||*text=='-')text++;
    while(*text=='0'&&isdigit((unsigned char)text[1]))text++;
    size_t n=0;for(const char *p=text;*p;p++)if(*p!='_')n++;
    if(!n)return dupstr("0");
    char *r=(char*)malloc(n+(neg?2:1));size_t j=0;if(neg)r[j++]='-';for(const char *p=text;*p;p++)if(*p!='_')r[j++]=*p;r[j]=0;
    if(!strcmp(r,"-0")){free(r);return dupstr("0");}return r;
}
static int abs_cmp(const char *a,const char *b){a=digits_of(a);b=digits_of(b);size_t na=strlen(a),nb=strlen(b);if(na!=nb)return na<nb?-1:1;int c=strcmp(a,b);return c<0?-1:c>0?1:0;}
static char *abs_add(const char *a,const char *b){
    a=digits_of(a);b=digits_of(b);size_t na=strlen(a),nb=strlen(b),n=(na>nb?na:nb)+1;char *r=(char*)malloc(n+1);r[n]=0;int carry=0;
    for(size_t k=0;k<n;k++){int da=na>k?a[na-1-k]-'0':0,db=nb>k?b[nb-1-k]-'0':0,s=da+db+carry;r[n-1-k]=(char)('0'+s%10);carry=s/10;}
    char *out=canonical(r);free(r);return out;
}
static char *abs_sub(const char *a,const char *b){
    a=digits_of(a);b=digits_of(b);size_t na=strlen(a),nb=strlen(b);char *r=(char*)malloc(na+1);r[na]=0;int borrow=0;
    for(size_t k=0;k<na;k++){int da=a[na-1-k]-'0'-borrow,db=nb>k?b[nb-1-k]-'0':0;if(da<db){da+=10;borrow=1;}else borrow=0;r[na-1-k]=(char)('0'+da-db);}
    char *out=canonical(r);free(r);return out;
}
static char *negate(const char *a){if(!strcmp(a,"0"))return dupstr("0");if(a[0]=='-')return dupstr(a+1);size_t n=strlen(a);char *r=(char*)malloc(n+2);r[0]='-';memcpy(r+1,a,n+1);return r;}
static char *big_add(const char *a,const char *b){
    if(negative(a)==negative(b)){char *v=abs_add(a,b);if(negative(a)){char *r=negate(v);free(v);return r;}return v;}
    int c=abs_cmp(a,b);if(!c)return dupstr("0");const char *large=c>0?a:b,*small=c>0?b:a;char *v=abs_sub(large,small);if(negative(large)){char *r=negate(v);free(v);return r;}return v;
}
static char *big_sub(const char *a,const char *b){char *n=negate(b);char *r=big_add(a,n);free(n);return r;}
static char *big_mul(const char *a,const char *b){
    const char *x=digits_of(a),*y=digits_of(b);size_t nx=strlen(x),ny=strlen(y);if(!strcmp(x,"0")||!strcmp(y,"0"))return dupstr("0");
    int *v=(int*)calloc(nx+ny,sizeof(int));for(size_t i=0;i<nx;i++)for(size_t j=0;j<ny;j++)v[i+j+1]+=(x[i]-'0')*(y[j]-'0');
    for(size_t k=nx+ny-1;k>0;k--){v[k-1]+=v[k]/10;v[k]%=10;}char *raw=(char*)malloc(nx+ny+1);for(size_t i=0;i<nx+ny;i++)raw[i]=(char)('0'+v[i]);raw[nx+ny]=0;free(v);char *c=canonical(raw);free(raw);
    if(negative(a)!=negative(b)){char *r=negate(c);free(c);return r;}return c;
}
static void big_divmod(const char *a,const char *b,char **qout,char **rout){
    if(!strcmp(digits_of(b),"0")){*qout=NULL;*rout=NULL;return;}const char *x=digits_of(a),*y=digits_of(b);size_t n=strlen(x);char *q=(char*)malloc(n+1),*rem=dupstr("0");
    for(size_t i=0;i<n;i++){size_t rn=strlen(rem);char *next=(char*)malloc(rn+2);if(!strcmp(rem,"0")){next[0]=x[i];next[1]=0;}else{memcpy(next,rem,rn);next[rn]=x[i];next[rn+1]=0;}free(rem);rem=canonical(next);free(next);int d=0;while(abs_cmp(rem,y)>=0){char *z=abs_sub(rem,y);free(rem);rem=z;d++;}q[i]=(char)('0'+d);}
    q[n]=0;char *qc=canonical(q);free(q);if(negative(a)!=negative(b)){char *z=negate(qc);free(qc);qc=z;}if(negative(a)&&strcmp(rem,"0")){char *z=negate(rem);free(rem);rem=z;}*qout=qc;*rout=rem;
}
static int big_cmp(const char *a,const char *b){if(negative(a)!=negative(b))return negative(a)?-1:1;int c=abs_cmp(a,b);return negative(a)?-c:c;}

typedef enum expr_kind { EX_LITERAL,EX_VARIABLE,EX_UNARY,EX_BINARY,EX_CALL,EX_ASSIGN } expr_kind;
typedef struct expr {expr_kind kind;tc_token_kind op;char *text;struct expr *left,*right;struct expr **args;size_t arg_count;} expr;
typedef enum stmt_kind { ST_BLOCK,ST_LET,ST_EXPR,ST_IF,ST_WHILE,ST_BREAK,ST_CONTINUE,ST_RETURN } stmt_kind;
typedef struct stmt {stmt_kind kind;char *name;expr *value,*condition;struct stmt *then_branch,*else_branch;struct stmt **items;size_t count;} stmt;
typedef struct function {char *name;char **params;size_t param_count;stmt *body;} function;
typedef struct state_decl {char *name;expr *initial;} state_decl;
struct tc_script_program {state_decl *states;size_t state_count;function *functions;size_t function_count;};

typedef struct parser {tc_tokens tokens;size_t current;tc_error *error;int failed;} parser;
static tc_token *cur(parser *p){return &p->tokens.items[p->current];}
static tc_token *prev(parser *p){return &p->tokens.items[p->current-1];}
static int check(parser *p,tc_token_kind k){return cur(p)->kind==k;}
static tc_token *take(parser *p){if(!check(p,TC_EOF))p->current++;return prev(p);}
static int accept(parser *p,tc_token_kind k){if(!check(p,k))return 0;take(p);return 1;}
static tc_token *expect(parser *p,tc_token_kind k,const char *m){if(check(p,k))return take(p);set_error(p->error,cur(p),m);p->failed=1;return cur(p);}
static expr *new_expr(expr_kind k){expr *e=(expr*)calloc(1,sizeof(*e));if(e)e->kind=k;return e;}
static stmt *new_stmt(stmt_kind k){stmt *s=(stmt*)calloc(1,sizeof(*s));if(s)s->kind=k;return s;}
static void expr_free(expr *e){if(!e)return;free(e->text);expr_free(e->left);expr_free(e->right);for(size_t i=0;i<e->arg_count;i++)expr_free(e->args[i]);free(e->args);free(e);}
static void stmt_free(stmt *s){if(!s)return;free(s->name);expr_free(s->value);expr_free(s->condition);stmt_free(s->then_branch);stmt_free(s->else_branch);for(size_t i=0;i<s->count;i++)stmt_free(s->items[i]);free(s->items);free(s);}
static int append_ptr(void ***a,size_t *n,void *item){void *p=realloc(*a,(*n+1)*sizeof(void*));if(!p)return 0;*a=(void**)p;(*a)[(*n)++]=item;return 1;}

static expr *parse_expression(parser *p);
static expr *primary(parser *p){
    if(accept(p,TC_INTEGER)){expr *e=new_expr(EX_LITERAL);e->text=canonical(prev(p)->lexeme);return e;}
    if(accept(p,TC_KW_TRUE)||accept(p,TC_KW_FALSE)){expr *e=new_expr(EX_LITERAL);e->text=dupstr(prev(p)->kind==TC_KW_TRUE?"1":"0");return e;}
    if(accept(p,TC_IDENTIFIER)){
        char *name=dupstr(prev(p)->lexeme);
        if(accept(p,TC_LPAREN)){expr *e=new_expr(EX_CALL);e->text=name;if(!check(p,TC_RPAREN))do{append_ptr((void***)&e->args,&e->arg_count,parse_expression(p));}while(accept(p,TC_COMMA));expect(p,TC_RPAREN,"expected ')' after arguments");return e;}
        expr *e=new_expr(EX_VARIABLE);e->text=name;return e;
    }
    if(accept(p,TC_LPAREN)){expr *e=parse_expression(p);expect(p,TC_RPAREN,"expected ')'");return e;}
    set_error(p->error,cur(p),"expected expression");p->failed=1;take(p);expr *e=new_expr(EX_LITERAL);e->text=dupstr("0");return e;
}
static expr *unary(parser *p){if(accept(p,TC_MINUS)||accept(p,TC_BANG)||accept(p,TC_PLUS)){expr *e=new_expr(EX_UNARY);e->op=prev(p)->kind;e->right=unary(p);return e;}return primary(p);}
static expr *binary_level(parser *p,expr *(*lower)(parser*),const tc_token_kind *ops,size_t n){expr *e=lower(p);for(;;){size_t i;for(i=0;i<n;i++)if(check(p,ops[i]))break;if(i==n)break;tc_token_kind op=take(p)->kind;expr *r=lower(p),*b=new_expr(EX_BINARY);b->op=op;b->left=e;b->right=r;e=b;}return e;}
static expr *factor(parser *p){static const tc_token_kind o[]={TC_STAR,TC_SLASH,TC_PERCENT};return binary_level(p,unary,o,3);}
static expr *term(parser *p){static const tc_token_kind o[]={TC_PLUS,TC_MINUS};return binary_level(p,factor,o,2);}
static expr *compare(parser *p){static const tc_token_kind o[]={TC_LESS,TC_LESS_EQUAL,TC_GREATER,TC_GREATER_EQUAL};return binary_level(p,term,o,4);}
static expr *equality(parser *p){static const tc_token_kind o[]={TC_EQUAL_EQUAL,TC_BANG_EQUAL};return binary_level(p,compare,o,2);}
static expr *logic_and(parser *p){static const tc_token_kind o[]={TC_AND_AND};return binary_level(p,equality,o,1);}
static expr *logic_or(parser *p){static const tc_token_kind o[]={TC_OR_OR};return binary_level(p,logic_and,o,1);}
static expr *assignment(parser *p){
    expr *left=logic_or(p);if(accept(p,TC_EQUAL)||accept(p,TC_PLUS_EQUAL)||accept(p,TC_MINUS_EQUAL)||accept(p,TC_STAR_EQUAL)||accept(p,TC_SLASH_EQUAL)||accept(p,TC_PERCENT_EQUAL)){
        tc_token_kind op=prev(p)->kind;expr *right=assignment(p);if(left->kind!=EX_VARIABLE){set_error(p->error,prev(p),"invalid assignment target");p->failed=1;}expr *e=new_expr(EX_ASSIGN);e->op=op;e->text=left->text;left->text=NULL;expr_free(left);e->right=right;return e;
    }return left;
}
static expr *parse_expression(parser *p){return assignment(p);}

static void skip_type(parser *p){if(accept(p,TC_COLON))while(!check(p,TC_EQUAL)&&!check(p,TC_COMMA)&&!check(p,TC_RPAREN)&&!check(p,TC_LBRACE)&&!check(p,TC_SEMICOLON)&&!check(p,TC_EOF))take(p);}
static stmt *parse_statement(parser *p);
static stmt *parse_block(parser *p){stmt *s=new_stmt(ST_BLOCK);while(!check(p,TC_RBRACE)&&!check(p,TC_EOF))append_ptr((void***)&s->items,&s->count,parse_statement(p));expect(p,TC_RBRACE,"expected '}'");return s;}
static stmt *parse_statement(parser *p){
    if(accept(p,TC_LBRACE))return parse_block(p);
    if(accept(p,TC_KW_LET)||accept(p,TC_KW_VAR)){stmt *s=new_stmt(ST_LET);s->name=dupstr(expect(p,TC_IDENTIFIER,"expected variable name")->lexeme);skip_type(p);if(accept(p,TC_EQUAL))s->value=parse_expression(p);else{s->value=new_expr(EX_LITERAL);s->value->text=dupstr("0");}expect(p,TC_SEMICOLON,"expected ';'");return s;}
    if(accept(p,TC_KW_IF)){stmt *s=new_stmt(ST_IF);expect(p,TC_LPAREN,"expected '('");s->condition=parse_expression(p);expect(p,TC_RPAREN,"expected ')'");s->then_branch=parse_statement(p);if(accept(p,TC_KW_ELSE))s->else_branch=parse_statement(p);return s;}
    if(accept(p,TC_KW_WHILE)){stmt *s=new_stmt(ST_WHILE);expect(p,TC_LPAREN,"expected '('");s->condition=parse_expression(p);expect(p,TC_RPAREN,"expected ')'");s->then_branch=parse_statement(p);return s;}
    if(accept(p,TC_KW_BREAK)){stmt *s=new_stmt(ST_BREAK);expect(p,TC_SEMICOLON,"expected ';'");return s;}
    if(accept(p,TC_KW_CONTINUE)){stmt *s=new_stmt(ST_CONTINUE);expect(p,TC_SEMICOLON,"expected ';'");return s;}
    if(accept(p,TC_KW_RETURN)){stmt *s=new_stmt(ST_RETURN);if(!check(p,TC_SEMICOLON))s->value=parse_expression(p);expect(p,TC_SEMICOLON,"expected ';'");return s;}
    stmt *s=new_stmt(ST_EXPR);s->value=parse_expression(p);expect(p,TC_SEMICOLON,"expected ';'");return s;
}
static int parse_state(parser *p,tc_script_program *program){
    state_decl d={0};d.name=dupstr(expect(p,TC_IDENTIFIER,"expected state name")->lexeme);skip_type(p);expect(p,TC_EQUAL,"expected '=' after state");d.initial=parse_expression(p);expect(p,TC_SEMICOLON,"expected ';'");void *q=realloc(program->states,(program->state_count+1)*sizeof(*program->states));if(!q)return 0;program->states=(state_decl*)q;program->states[program->state_count++]=d;return 1;
}
static int parse_function(parser *p,tc_script_program *program){
    function f={0};f.name=dupstr(expect(p,TC_IDENTIFIER,"expected function name")->lexeme);expect(p,TC_LPAREN,"expected '('");
    if(!check(p,TC_RPAREN))do{char *param=dupstr(expect(p,TC_IDENTIFIER,"expected parameter name")->lexeme);skip_type(p);void *q=realloc(f.params,(f.param_count+1)*sizeof(char*));f.params=(char**)q;f.params[f.param_count++]=param;}while(accept(p,TC_COMMA));
    expect(p,TC_RPAREN,"expected ')'");if(accept(p,TC_ARROW))while(!check(p,TC_LBRACE)&&!check(p,TC_EOF))take(p);expect(p,TC_LBRACE,"expected function body");f.body=parse_block(p);void *q=realloc(program->functions,(program->function_count+1)*sizeof(*program->functions));if(!q)return 0;program->functions=(function*)q;program->functions[program->function_count++]=f;return 1;
}
tc_script_program *tc_compile_script(const char *source,tc_error *error){
    if(error)memset(error,0,sizeof(*error));
    parser p={0};p.tokens=tc_tokenize(source);p.error=error;tc_script_program *program=(tc_script_program*)calloc(1,sizeof(*program));
    while(!check(&p,TC_EOF)&&!p.failed){if(check(&p,TC_IDENTIFIER)&&!strcmp(cur(&p)->lexeme,"state")){take(&p);parse_state(&p,program);}else if(accept(&p,TC_KW_FN))parse_function(&p,program);else{set_error(error,cur(&p),"expected state or function declaration");p.failed=1;}}
    tc_tokens_free(&p.tokens);if(p.failed){tc_script_program_free(program);return NULL;}return program;
}
void tc_script_program_free(tc_script_program *p){if(!p)return;for(size_t i=0;i<p->state_count;i++){free(p->states[i].name);expr_free(p->states[i].initial);}free(p->states);for(size_t i=0;i<p->function_count;i++){function *f=&p->functions[i];free(f->name);for(size_t j=0;j<f->param_count;j++)free(f->params[j]);free(f->params);stmt_free(f->body);}free(p->functions);free(p);}

typedef struct binding {char *name,*value;} binding;
typedef struct frame {binding *vars;size_t count;struct frame *parent;} frame;
struct tc_script_runtime {const tc_script_program *program;binding *states;size_t state_count;char *scratch;size_t steps;};
static binding *find_binding(tc_script_runtime *r,frame *f,const char *name){for(frame *x=f;x;x=x->parent)for(size_t i=x->count;i>0;i--)if(!strcmp(x->vars[i-1].name,name))return &x->vars[i-1];for(size_t i=0;i<r->state_count;i++)if(!strcmp(r->states[i].name,name))return &r->states[i];return NULL;}
static function *find_function(const tc_script_program *p,const char *name){for(size_t i=0;i<p->function_count;i++)if(!strcmp(p->functions[i].name,name))return &p->functions[i];return NULL;}
typedef enum flow { FLOW_NORMAL,FLOW_BREAK,FLOW_CONTINUE,FLOW_RETURN,FLOW_ERROR } flow;
typedef struct result {flow flow;char *value;} result;
static char *eval(tc_script_runtime *r,frame *f,const expr *e,tc_error *error);
static result execute(tc_script_runtime *r,frame *f,const stmt *s,tc_error *error);
static int truth(const char *v){return strcmp(v,"0")&&strcmp(v,"false")&&v[0];}
static char *call(tc_script_runtime *r,frame *parent,const char *name,char **args,size_t n,tc_error *error){
    function *fn=find_function(r->program,name);if(!fn){snprintf(error->message,sizeof(error->message),"unknown function '%s'",name);return NULL;}if(fn->param_count!=n){snprintf(error->message,sizeof(error->message),"wrong argument count for '%s'",name);return NULL;}
    frame local={0};local.parent=parent;local.count=n;local.vars=(binding*)calloc(n,sizeof(binding));for(size_t i=0;i<n;i++){local.vars[i].name=dupstr(fn->params[i]);local.vars[i].value=dupstr(args[i]);}
    result out=execute(r,&local,fn->body,error);for(size_t i=0;i<n;i++){free(local.vars[i].name);free(local.vars[i].value);}free(local.vars);if(out.flow==FLOW_ERROR)return NULL;if(out.flow==FLOW_RETURN)return out.value;free(out.value);return dupstr("0");
}
static char *eval(tc_script_runtime *r,frame *f,const expr *e,tc_error *error){
    if(++r->steps>10000000){snprintf(error->message,sizeof(error->message),"execution limit exceeded");return NULL;}
    if(e->kind==EX_LITERAL)return dupstr(e->text);
    if(e->kind==EX_VARIABLE){binding *b=find_binding(r,f,e->text);if(!b){snprintf(error->message,sizeof(error->message),"unknown variable '%s'",e->text);return NULL;}return dupstr(b->value);}
    if(e->kind==EX_CALL){char **args=(char**)calloc(e->arg_count,sizeof(char*));for(size_t i=0;i<e->arg_count;i++){args[i]=eval(r,f,e->args[i],error);if(!args[i]){for(size_t j=0;j<i;j++)free(args[j]);free(args);return NULL;}}char *v=call(r,f,e->text,args,e->arg_count,error);for(size_t i=0;i<e->arg_count;i++)free(args[i]);free(args);return v;}
    if(e->kind==EX_UNARY){char *v=eval(r,f,e->right,error);if(!v)return NULL;char *out=e->op==TC_MINUS?negate(v):e->op==TC_BANG?dupstr(truth(v)?"0":"1"):dupstr(v);free(v);return out;}
    if(e->kind==EX_ASSIGN){binding *b=find_binding(r,f,e->text);if(!b){snprintf(error->message,sizeof(error->message),"unknown assignment target '%s'",e->text);return NULL;}char *v=eval(r,f,e->right,error);if(!v)return NULL;char *out=NULL;if(e->op==TC_EQUAL)out=dupstr(v);else if(e->op==TC_PLUS_EQUAL)out=big_add(b->value,v);else if(e->op==TC_MINUS_EQUAL)out=big_sub(b->value,v);else if(e->op==TC_STAR_EQUAL)out=big_mul(b->value,v);else{char *q=NULL,*m=NULL;big_divmod(b->value,v,&q,&m);if(!q){snprintf(error->message,sizeof(error->message),"division by zero");free(v);return NULL;}out=e->op==TC_SLASH_EQUAL?q:m;free(e->op==TC_SLASH_EQUAL?m:q);}free(v);free(b->value);b->value=dupstr(out);return out;}
    char *a=eval(r,f,e->left,error);if(!a)return NULL;if(e->op==TC_AND_AND&&!truth(a)){free(a);return dupstr("0");}if(e->op==TC_OR_OR&&truth(a)){free(a);return dupstr("1");}char *b=eval(r,f,e->right,error);if(!b){free(a);return NULL;}char *out=NULL;
    switch(e->op){case TC_PLUS:out=big_add(a,b);break;case TC_MINUS:out=big_sub(a,b);break;case TC_STAR:out=big_mul(a,b);break;case TC_SLASH:case TC_PERCENT:{char *q=NULL,*m=NULL;big_divmod(a,b,&q,&m);if(!q)snprintf(error->message,sizeof(error->message),"division by zero");else{out=e->op==TC_SLASH?q:m;free(e->op==TC_SLASH?m:q);}break;}case TC_EQUAL_EQUAL:out=dupstr(big_cmp(a,b)==0?"1":"0");break;case TC_BANG_EQUAL:out=dupstr(big_cmp(a,b)!=0?"1":"0");break;case TC_LESS:out=dupstr(big_cmp(a,b)<0?"1":"0");break;case TC_LESS_EQUAL:out=dupstr(big_cmp(a,b)<=0?"1":"0");break;case TC_GREATER:out=dupstr(big_cmp(a,b)>0?"1":"0");break;case TC_GREATER_EQUAL:out=dupstr(big_cmp(a,b)>=0?"1":"0");break;case TC_AND_AND:case TC_OR_OR:out=dupstr(truth(b)?"1":"0");break;default:out=dupstr("0");}
    free(a);free(b);return out;
}
static result execute(tc_script_runtime *r,frame *f,const stmt *s,tc_error *error){
    result z={FLOW_NORMAL,NULL};if(s->kind==ST_BLOCK){frame local={0};local.parent=f;for(size_t i=0;i<s->count;i++){z=execute(r,&local,s->items[i],error);if(z.flow!=FLOW_NORMAL)break;}for(size_t i=0;i<local.count;i++){free(local.vars[i].name);free(local.vars[i].value);}free(local.vars);return z;}
    if(s->kind==ST_LET){char *v=eval(r,f,s->value,error);if(!v){z.flow=FLOW_ERROR;return z;}void *q=realloc(f->vars,(f->count+1)*sizeof(binding));f->vars=(binding*)q;f->vars[f->count].name=dupstr(s->name);f->vars[f->count].value=v;f->count++;return z;}
    if(s->kind==ST_EXPR){z.value=eval(r,f,s->value,error);if(!z.value)z.flow=FLOW_ERROR;free(z.value);z.value=NULL;return z;}
    if(s->kind==ST_IF){char *v=eval(r,f,s->condition,error);if(!v){z.flow=FLOW_ERROR;return z;}int yes=truth(v);free(v);if(yes)return execute(r,f,s->then_branch,error);if(s->else_branch)return execute(r,f,s->else_branch,error);return z;}
    if(s->kind==ST_WHILE){for(;;){char *v=eval(r,f,s->condition,error);if(!v){z.flow=FLOW_ERROR;return z;}int yes=truth(v);free(v);if(!yes)return z;z=execute(r,f,s->then_branch,error);if(z.flow==FLOW_BREAK){z.flow=FLOW_NORMAL;return z;}if(z.flow==FLOW_CONTINUE){z.flow=FLOW_NORMAL;continue;}if(z.flow!=FLOW_NORMAL)return z;}}
    if(s->kind==ST_BREAK){z.flow=FLOW_BREAK;return z;}if(s->kind==ST_CONTINUE){z.flow=FLOW_CONTINUE;return z;}if(s->kind==ST_RETURN){z.flow=FLOW_RETURN;z.value=s->value?eval(r,f,s->value,error):dupstr("0");if(!z.value)z.flow=FLOW_ERROR;return z;}return z;
}
tc_script_runtime *tc_script_runtime_create(const tc_script_program *p){
    if(!p)return NULL;
    tc_script_runtime *r=(tc_script_runtime*)calloc(1,sizeof(*r));r->program=p;r->state_count=p->state_count;r->states=(binding*)calloc(r->state_count,sizeof(binding));frame none={0};tc_error e={0};for(size_t i=0;i<r->state_count;i++){r->states[i].name=dupstr(p->states[i].name);r->states[i].value=eval(r,&none,p->states[i].initial,&e);if(!r->states[i].value)r->states[i].value=dupstr("0");}return r;
}
void tc_script_runtime_free(tc_script_runtime *r){if(!r)return;for(size_t i=0;i<r->state_count;i++){free(r->states[i].name);free(r->states[i].value);}free(r->states);free(r->scratch);free(r);}
int tc_script_invoke(tc_script_runtime *r,const char *function,tc_error *error){if(error)memset(error,0,sizeof(*error));r->steps=0;char *v=call(r,NULL,function,NULL,0,error);if(!v)return 0;free(v);return 1;}
const char *tc_script_value(const tc_script_runtime *r,const char *name){for(size_t i=0;i<r->state_count;i++)if(!strcmp(r->states[i].name,name))return r->states[i].value;return "";}
char *tc_script_interpolate(const tc_script_runtime *r,const char *text){
    size_t cap=strlen(text)+1,n=0;char *out=(char*)malloc(cap);for(size_t i=0;text[i];){if(text[i]=='{'){const char *end=strchr(text+i+1,'}');if(end){char *name=dupn(text+i+1,(size_t)(end-text-i-1));const char *v=tc_script_value(r,name);free(name);size_t m=strlen(v);if(n+m+1>cap){cap=(n+m+1)*2;out=(char*)realloc(out,cap);}memcpy(out+n,v,m);n+=m;i=(size_t)(end-text)+1;continue;}}if(n+2>cap){cap*=2;out=(char*)realloc(out,cap);}out[n++]=text[i++];}out[n]=0;return out;
}
