#include "t_caret.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *d_dup(const char *s){size_t n=strlen(s);char *r=(char*)malloc(n+1);if(r)memcpy(r,s,n+1);return r;}
static void d_error(tc_error *e,const tc_token *t,const char *m){if(!e)return;snprintf(e->message,sizeof(e->message),"%s",m);e->line=t->span.begin.line;e->column=t->span.begin.column;}
typedef struct dparser {const char *source;tc_tokens tokens;size_t current;tc_error *error;int failed;char *script;size_t script_len,script_cap,clicks;} dparser;
static tc_token *dc(dparser *p){return &p->tokens.items[p->current];}
static tc_token *dp(dparser *p){return &p->tokens.items[p->current-1];}
static int dcheck(dparser *p,tc_token_kind k){return dc(p)->kind==k;}
static tc_token *dtake(dparser *p){if(!dcheck(p,TC_EOF))p->current++;return dp(p);}
static int daccept(dparser *p,tc_token_kind k){if(!dcheck(p,k))return 0;dtake(p);return 1;}
static tc_token *dexpect(dparser *p,tc_token_kind k,const char *m){if(dcheck(p,k))return dtake(p);d_error(p->error,dc(p),m);p->failed=1;return dc(p);}
static int is_name(dparser *p,const char *s){return dcheck(p,TC_IDENTIFIER)&&!strcmp(dc(p)->lexeme,s);}
static int take_name(dparser *p,const char *s){if(!is_name(p,s))return 0;dtake(p);return 1;}
static void script_append(dparser *p,const char *s,size_t n){if(p->script_len+n+2>p->script_cap){p->script_cap=(p->script_len+n+2)*2+64;p->script=(char*)realloc(p->script,p->script_cap);}memcpy(p->script+p->script_len,s,n);p->script_len+=n;p->script[p->script_len++]='\n';p->script[p->script_len]=0;}
static char *unquote(const tc_token *t){
    size_t n=strlen(t->lexeme);if(n<2)return d_dup("");char *r=(char*)malloc(n);size_t j=0;for(size_t i=1;i+1<n;i++){char c=t->lexeme[i];if(c=='\\'&&i+2<n){c=t->lexeme[++i];if(c=='n')c='\n';else if(c=='t')c='\t';else if(c=='r')c='\r';}r[j++]=c;}r[j]=0;return r;
}
static float number(dparser *p){int sign=daccept(p,TC_MINUS)?-1:1;tc_token *t;if(dcheck(p,TC_INTEGER)||dcheck(p,TC_FLOAT))t=dtake(p);else{d_error(p->error,dc(p),"expected number");p->failed=1;return 0;}return (float)(sign*strtod(t->lexeme,NULL));}
static tc_color color(dparser *p){
    char *s=unquote(dexpect(p,TC_STRING,"expected color string"));tc_color c={0,0,0,1};unsigned v=0;if(s[0]=='#'&&(strlen(s)==7||strlen(s)==9)){sscanf(s+1,"%x",&v);if(strlen(s)==7){c.red=(float)((v>>16)&255)/255;c.green=(float)((v>>8)&255)/255;c.blue=(float)(v&255)/255;}else{c.red=(float)((v>>24)&255)/255;c.green=(float)((v>>16)&255)/255;c.blue=(float)((v>>8)&255)/255;c.alpha=(float)(v&255)/255;}}else{d_error(p->error,dp(p),"expected #RRGGBB or #RRGGBBAA");p->failed=1;}free(s);return c;
}
static tc_vec3 vec3(dparser *p){tc_vec3 v={0};dexpect(p,TC_LBRACKET,"expected '['");v.x=number(p);dexpect(p,TC_COMMA,"expected ','");v.y=number(p);dexpect(p,TC_COMMA,"expected ','");v.z=number(p);dexpect(p,TC_RBRACKET,"expected ']'");return v;}
static tc_rect rect(dparser *p,int position){tc_rect r={0};dexpect(p,TC_LBRACKET,"expected '['");r.x=number(p);dexpect(p,TC_COMMA,"expected ','");r.y=number(p);if(!position){dexpect(p,TC_COMMA,"expected ','");r.width=number(p);dexpect(p,TC_COMMA,"expected ','");r.height=number(p);}dexpect(p,TC_RBRACKET,"expected ']'");return r;}
static void semicolon(dparser *p){dexpect(p,TC_SEMICOLON,"expected ';'");}
static int add_element(tc_element **items,size_t *count,tc_element value){void *q=realloc(*items,(*count+1)*sizeof(**items));if(!q)return 0;*items=(tc_element*)q;(*items)[(*count)++]=value;return 1;}
static int add_font(tc_document *d,tc_font value){void *q=realloc(d->fonts,(d->font_count+1)*sizeof(*d->fonts));if(!q)return 0;d->fonts=(tc_font*)q;d->fonts[d->font_count++]=value;return 1;}
static int add_cube(tc_scene3d *s,tc_mesh3d value){void *q=realloc(s->cubes,(s->cube_count+1)*sizeof(*s->cubes));if(!q)return 0;s->cubes=(tc_mesh3d*)q;s->cubes[s->cube_count++]=value;return 1;}
static void skip_script_decl(dparser *p){
    size_t start=dc(p)->span.begin.offset;int braces=0,saw_brace=0;
    while(!dcheck(p,TC_EOF)){tc_token *t=dtake(p);if(t->kind==TC_LBRACE){braces++;saw_brace=1;}else if(t->kind==TC_RBRACE){if(saw_brace&&--braces==0){script_append(p,p->source+start,t->span.end.offset-start);return;}}else if(!saw_brace&&t->kind==TC_SEMICOLON){script_append(p,p->source+start,t->span.end.offset-start);return;}}
    d_error(p->error,dc(p),"unterminated script declaration");p->failed=1;
}
static char *click_handler(dparser *p){
    tc_token *open=dexpect(p,TC_LBRACE,"expected click handler body");size_t inner=open->span.end.offset;int depth=1;tc_token *close=open;
    while(depth&&!dcheck(p,TC_EOF)){close=dtake(p);if(close->kind==TC_LBRACE)depth++;else if(close->kind==TC_RBRACE)depth--;}
    if(depth){d_error(p->error,dc(p),"unterminated click handler");p->failed=1;return d_dup("");}
    char name[64];snprintf(name,sizeof(name),"__click_%zu",p->clicks++);char head[96];int hn=snprintf(head,sizeof(head),"fn %s() {",name);script_append(p,head,(size_t)hn);script_append(p,p->source+inner,close->span.begin.offset-inner);script_append(p,"}",1);return d_dup(name);
}
static tc_element parse_element(dparser *p,tc_element_kind kind){
    tc_element e={0};e.kind=kind;e.content=d_dup("");e.font=d_dup("");e.on_click=d_dup("");e.foreground=(tc_color){1,1,1,1};e.background=(tc_color){0,0,0,0};e.font_size=16;
    if(kind!=TC_PANEL){free(e.content);e.content=unquote(dexpect(p,TC_STRING,"expected element text"));}
    dexpect(p,TC_LBRACE,"expected '{'");while(!dcheck(p,TC_RBRACE)&&!dcheck(p,TC_EOF)&&!p->failed){
        if(take_name(p,"bounds")){dexpect(p,TC_COLON,"expected ':'");e.bounds=rect(p,0);semicolon(p);}
        else if(take_name(p,"position")){dexpect(p,TC_COLON,"expected ':'");tc_rect q=rect(p,1);e.bounds.x=q.x;e.bounds.y=q.y;semicolon(p);}
        else if(take_name(p,"background")){dexpect(p,TC_COLON,"expected ':'");e.background=color(p);semicolon(p);}
        else if(take_name(p,"color")){dexpect(p,TC_COLON,"expected ':'");e.foreground=color(p);semicolon(p);}
        else if(take_name(p,"size")){dexpect(p,TC_COLON,"expected ':'");e.font_size=number(p);semicolon(p);}
        else if(take_name(p,"font")){dexpect(p,TC_COLON,"expected ':'");free(e.font);e.font=unquote(dexpect(p,TC_STRING,"expected font name"));semicolon(p);}
        else if(take_name(p,"on")){if(!take_name(p,"click")){d_error(p->error,dc(p),"expected click");p->failed=1;}free(e.on_click);e.on_click=click_handler(p);}
        else if(take_name(p,"panel")){tc_element c=parse_element(p,TC_PANEL);add_element(&e.children,&e.child_count,c);}
        else if(take_name(p,"text")){tc_element c=parse_element(p,TC_TEXT);add_element(&e.children,&e.child_count,c);}
        else if(take_name(p,"button")){tc_element c=parse_element(p,TC_BUTTON);add_element(&e.children,&e.child_count,c);}
        else{d_error(p->error,dc(p),"unknown element property");p->failed=1;}
    }dexpect(p,TC_RBRACE,"expected '}'");return e;
}
static tc_font parse_font(dparser *p){
    tc_font f={0};f.name=unquote(dexpect(p,TC_STRING,"expected font name"));f.family=d_dup("");f.source=d_dup("");f.weight=400;dexpect(p,TC_LBRACE,"expected '{'");
    while(!dcheck(p,TC_RBRACE)&&!dcheck(p,TC_EOF)&&!p->failed){if(take_name(p,"family")){dexpect(p,TC_COLON,"expected ':'");free(f.family);f.family=unquote(dexpect(p,TC_STRING,"expected family"));semicolon(p);}else if(take_name(p,"source")){dexpect(p,TC_COLON,"expected ':'");free(f.source);f.source=unquote(dexpect(p,TC_STRING,"expected source"));semicolon(p);}else if(take_name(p,"weight")){dexpect(p,TC_COLON,"expected ':'");f.weight=(int)number(p);semicolon(p);}else if(take_name(p,"italic")){dexpect(p,TC_COLON,"expected ':'");f.italic=daccept(p,TC_KW_TRUE)?1:daccept(p,TC_KW_FALSE)?0:(p->failed=1,0);semicolon(p);}else{d_error(p->error,dc(p),"unknown font property");p->failed=1;}}
    dexpect(p,TC_RBRACE,"expected '}'");return f;
}
static tc_mesh3d parse_cube(dparser *p){
    tc_mesh3d m={0};m.scale=(tc_vec3){1,1,1};m.color=(tc_color){.43f,.36f,.98f,1};dexpect(p,TC_LBRACE,"expected '{'");
    while(!dcheck(p,TC_RBRACE)&&!dcheck(p,TC_EOF)&&!p->failed){if(take_name(p,"position")){dexpect(p,TC_COLON,"expected ':'");m.position=vec3(p);semicolon(p);}else if(take_name(p,"rotation")){dexpect(p,TC_COLON,"expected ':'");m.rotation_degrees=vec3(p);semicolon(p);}else if(take_name(p,"spin")){dexpect(p,TC_COLON,"expected ':'");m.spin_degrees_per_second=vec3(p);semicolon(p);}else if(take_name(p,"scale")){dexpect(p,TC_COLON,"expected ':'");m.scale=vec3(p);semicolon(p);}else if(take_name(p,"color")){dexpect(p,TC_COLON,"expected ':'");m.color=color(p);semicolon(p);}else{d_error(p->error,dc(p),"unknown cube property");p->failed=1;}}
    dexpect(p,TC_RBRACE,"expected '}'");return m;
}
static tc_scene3d *parse_scene3d(dparser *p){
    tc_scene3d *s=(tc_scene3d*)calloc(1,sizeof(*s));s->camera=(tc_vec3){0,1.5f,6};s->field_of_view_degrees=55;dexpect(p,TC_LBRACE,"expected '{'");
    while(!dcheck(p,TC_RBRACE)&&!dcheck(p,TC_EOF)&&!p->failed){if(take_name(p,"camera")){dexpect(p,TC_COLON,"expected ':'");s->camera=vec3(p);semicolon(p);}else if(take_name(p,"target")){dexpect(p,TC_COLON,"expected ':'");s->target=vec3(p);semicolon(p);}else if(take_name(p,"fov")){dexpect(p,TC_COLON,"expected ':'");s->field_of_view_degrees=number(p);semicolon(p);}else if(take_name(p,"cube")){add_cube(s,parse_cube(p));}else{d_error(p->error,dc(p),"unknown scene3d property");p->failed=1;}}
    dexpect(p,TC_RBRACE,"expected '}'");return s;
}
static void free_element(tc_element *e){free(e->content);free(e->font);free(e->on_click);for(size_t i=0;i<e->child_count;i++)free_element(&e->children[i]);free(e->children);}
void tc_document_free(tc_document *d){if(!d)return;free(d->title);for(size_t i=0;i<d->font_count;i++){free(d->fonts[i].name);free(d->fonts[i].family);free(d->fonts[i].source);}free(d->fonts);for(size_t i=0;i<d->element_count;i++)free_element(&d->elements[i]);free(d->elements);if(d->scene3d){free(d->scene3d->cubes);free(d->scene3d);}tc_script_program_free(d->script);memset(d,0,sizeof(*d));}
int tc_parse_document(const char *source,tc_document *d,tc_error *error){
    if(error)memset(error,0,sizeof(*error));
    memset(d,0,sizeof(*d));d->title=d_dup("T_Caret");d->viewport_width=960;d->viewport_height=600;d->background=(tc_color){.05f,.07f,.12f,1};dparser p={0};p.source=source;p.tokens=tc_tokenize(source);p.error=error;
    if(!take_name(&p,"app")){d_error(error,dc(&p),"expected app declaration");p.failed=1;}else{free(d->title);d->title=unquote(dexpect(&p,TC_STRING,"expected app title"));dexpect(&p,TC_LBRACE,"expected '{'");}
    while(!dcheck(&p,TC_RBRACE)&&!dcheck(&p,TC_EOF)&&!p.failed){
        if(is_name(&p,"state")||dcheck(&p,TC_KW_FN))skip_script_decl(&p);
        else if(take_name(&p,"viewport")){dexpect(&p,TC_COLON,"expected ':'");tc_rect r=rect(&p,1);d->viewport_width=r.x;d->viewport_height=r.y;semicolon(&p);}
        else if(take_name(&p,"background")){dexpect(&p,TC_COLON,"expected ':'");d->background=color(&p);semicolon(&p);}
        else if(take_name(&p,"font"))add_font(d,parse_font(&p));
        else if(take_name(&p,"scene3d"))d->scene3d=parse_scene3d(&p);
        else if(take_name(&p,"panel"))add_element(&d->elements,&d->element_count,parse_element(&p,TC_PANEL));
        else if(take_name(&p,"text"))add_element(&d->elements,&d->element_count,parse_element(&p,TC_TEXT));
        else if(take_name(&p,"button"))add_element(&d->elements,&d->element_count,parse_element(&p,TC_BUTTON));
        else{d_error(error,dc(&p),"unknown app item");p.failed=1;}
    }
    dexpect(&p,TC_RBRACE,"expected final '}'");if(!p.failed){if(!p.script)p.script=d_dup("");d->script=tc_compile_script(p.script,error);if(!d->script)p.failed=1;}
    free(p.script);tc_tokens_free(&p.tokens);if(p.failed){tc_document_free(d);return 0;}return 1;
}
