#include "t_caret.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>

typedef struct browser_state {tc_document *doc;tc_script_runtime *runtime;HWND window;double start;} browser_state;
static browser_state *active;
static double now_seconds(void){return (double)clock()/CLOCKS_PER_SEC;}
static COLORREF rgb(tc_color c){int r=(int)(fmaxf(0,fminf(1,c.red))*255),g=(int)(fmaxf(0,fminf(1,c.green))*255),b=(int)(fmaxf(0,fminf(1,c.blue))*255);return RGB(r,g,b);}
static void fill(HDC dc,float x,float y,float w,float h,tc_color c){RECT r={(LONG)x,(LONG)y,(LONG)(x+w+1),(LONG)(y+h+1)};HBRUSH b=CreateSolidBrush(rgb(c));FillRect(dc,&r,b);DeleteObject(b);}
static const tc_font *find_font(const tc_document *d,const char *name){for(size_t i=0;i<d->font_count;i++)if(!strcmp(d->fonts[i].name,name))return &d->fonts[i];return NULL;}
static void draw_text(browser_state *s,HDC dc,float x,float y,float size,tc_color c,const char *font,const char *text){
    const tc_font *f=find_font(s->doc,font);const char *family=f&&f->family[0]?f->family:"Segoe UI";int weight=f?f->weight:400;int italic=f?f->italic:0;HFONT h=CreateFontA(-(int)size,0,0,0,weight,italic,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,family);HFONT old=(HFONT)SelectObject(dc,h);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,rgb(c));char *shown=tc_script_interpolate(s->runtime,text);TextOutA(dc,(int)x,(int)y,shown,(int)strlen(shown));free(shown);SelectObject(dc,old);DeleteObject(h);
}
static void draw_element(browser_state *s,HDC dc,const tc_element *e,float px,float py){
    float x=px+e->bounds.x,y=py+e->bounds.y;if(e->kind==TC_PANEL){fill(dc,x,y,e->bounds.width,e->bounds.height,e->background);for(size_t i=0;i<e->child_count;i++)draw_element(s,dc,&e->children[i],x,y);}else if(e->kind==TC_TEXT)draw_text(s,dc,x,y,e->font_size,e->foreground,e->font,e->content);else{fill(dc,x,y,e->bounds.width,e->bounds.height,e->background);char *shown=tc_script_interpolate(s->runtime,e->content);SIZE ext={0};HFONT h=CreateFontA(-(int)e->font_size,0,0,0,600,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,"Segoe UI"),old=(HFONT)SelectObject(dc,h);GetTextExtentPoint32A(dc,shown,(int)strlen(shown),&ext);SelectObject(dc,old);DeleteObject(h);draw_text(s,dc,x+(e->bounds.width-ext.cx)*.5f,y+(e->bounds.height-e->font_size)*.5f,e->font_size,e->foreground,e->font,e->content);free(shown);}
}
typedef struct point3 {float x,y,z;} point3;
static point3 rotate(point3 p,tc_vec3 degrees){float ax=degrees.x*0.0174532925f,ay=degrees.y*0.0174532925f,az=degrees.z*0.0174532925f;float c=cosf(ax),s=sinf(ax),y=p.y*c-p.z*s,z=p.y*s+p.z*c;p.y=y;p.z=z;c=cosf(ay);s=sinf(ay);float x=p.x*c+p.z*s;z=-p.x*s+p.z*c;p.x=x;p.z=z;c=cosf(az);s=sinf(az);x=p.x*c-p.y*s;y=p.x*s+p.y*c;p.x=x;p.y=y;return p;}
static POINT project(const tc_document *d,tc_vec3 camera,point3 p){float z=camera.z-p.z;if(z<.1f)z=.1f;float scale=(d->viewport_height*.5f)/tanf((d->scene3d->field_of_view_degrees*.0174532925f)*.5f);POINT q={(LONG)(d->viewport_width*.5f+(p.x-camera.x)*scale/z),(LONG)(d->viewport_height*.5f-(p.y-camera.y)*scale/z)};return q;}
static void draw_scene3d(browser_state *s,HDC dc){
    if(!s->doc->scene3d)return;
    static const int faces[6][4]={{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};double t=now_seconds()-s->start;
    for(size_t n=0;n<s->doc->scene3d->cube_count;n++){const tc_mesh3d *m=&s->doc->scene3d->cubes[n];POINT pts[8];for(int i=0;i<8;i++){point3 p={(i&1)?.5f:-.5f,(i&2)?.5f:-.5f,(i&4)?.5f:-.5f};p.x*=m->scale.x;p.y*=m->scale.y;p.z*=m->scale.z;tc_vec3 a={m->rotation_degrees.x+m->spin_degrees_per_second.x*(float)t,m->rotation_degrees.y+m->spin_degrees_per_second.y*(float)t,m->rotation_degrees.z+m->spin_degrees_per_second.z*(float)t};p=rotate(p,a);p.x+=m->position.x;p.y+=m->position.y;p.z+=m->position.z;pts[i]=project(s->doc,s->doc->scene3d->camera,p);}for(int f=0;f<6;f++){POINT poly[4];for(int k=0;k<4;k++)poly[k]=pts[faces[f][k]];float shade=.65f+.055f*f;tc_color c={m->color.red*shade,m->color.green*shade,m->color.blue*shade,1};HBRUSH b=CreateSolidBrush(rgb(c));HPEN pen=CreatePen(PS_SOLID,1,rgb(m->color));HGDIOBJ ob=SelectObject(dc,b),op=SelectObject(dc,pen);Polygon(dc,poly,4);SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(b);DeleteObject(pen);}}
}
static int click_element(browser_state *s,const tc_element *e,float px,float py,float mx,float my,tc_error *error){float x=px+e->bounds.x,y=py+e->bounds.y;if(e->kind==TC_PANEL){for(size_t i=e->child_count;i>0;i--)if(click_element(s,&e->children[i-1],x,y,mx,my,error))return 1;}else if(e->kind==TC_BUTTON&&e->on_click[0]&&mx>=x&&my>=y&&mx<x+e->bounds.width&&my<y+e->bounds.height){tc_script_invoke(s->runtime,e->on_click,error);InvalidateRect(s->window,NULL,FALSE);return 1;}return 0;}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    browser_state *s=active;if(msg==WM_ERASEBKGND)return 1;if(msg==WM_CLOSE){DestroyWindow(w);return 0;}if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}if(msg==WM_LBUTTONUP&&s){float x=(float)GET_X_LPARAM(lp),y=(float)GET_Y_LPARAM(lp);tc_error e={0};for(size_t i=s->doc->element_count;i>0;i--)if(click_element(s,&s->doc->elements[i-1],0,0,x,y,&e))break;return 0;}if(msg==WM_PAINT&&s){PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);fill(dc,0,0,s->doc->viewport_width,s->doc->viewport_height,s->doc->background);draw_scene3d(s,dc);for(size_t i=0;i<s->doc->element_count;i++)draw_element(s,dc,&s->doc->elements[i],0,0);EndPaint(w,&ps);return 0;}return DefWindowProcA(w,msg,wp,lp);
}
int tc_browser_run(tc_document *document,const tc_browser_options *options,tc_error *error){
    if(error)memset(error,0,sizeof(*error));
    browser_state s={0};s.doc=document;s.runtime=tc_script_runtime_create(document->script);s.start=now_seconds();active=&s;HINSTANCE instance=GetModuleHandleA(NULL);WNDCLASSA wc={0};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.lpszClassName="TCaretCWindow";RegisterClassA(&wc);RECT r={0,0,(LONG)document->viewport_width,(LONG)document->viewport_height};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);s.window=CreateWindowA(wc.lpszClassName,document->title,WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,instance,NULL);if(!s.window){snprintf(error->message,sizeof(error->message),"unable to create native window");tc_script_runtime_free(s.runtime);return 0;}if(!options||options->visible)ShowWindow(s.window,SW_SHOW);size_t frames=0,limit=options?options->frame_limit:0;MSG m;int running=1;while(running){while(PeekMessageA(&m,NULL,0,0,PM_REMOVE)){if(m.message==WM_QUIT){running=0;break;}TranslateMessage(&m);DispatchMessageA(&m);}if(!running)break;InvalidateRect(s.window,NULL,FALSE);UpdateWindow(s.window);frames++;if(limit&&frames>=limit)break;Sleep(16);}if(IsWindow(s.window))DestroyWindow(s.window);tc_script_runtime_free(s.runtime);active=NULL;return 1;
}
#else
int tc_browser_run(tc_document *document,const tc_browser_options *options,tc_error *error){(void)document;(void)options;if(error)memset(error,0,sizeof(*error));fprintf(stderr,"T_Caret C browser: headless mode (Win32 renderer unavailable)\n");return 1;}
#endif
