#include "t_caret.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file(const char *path){FILE *f=fopen(path,"rb");if(!f)return NULL;fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);char *s=(char*)malloc((size_t)n+1);if(!s){fclose(f);return NULL;}if(fread(s,1,(size_t)n,f)!=(size_t)n){free(s);fclose(f);return NULL;}s[n]=0;fclose(f);return s;}
int main(int argc,char **argv){
    const char *path=T_CARET_EXAMPLE_DOCUMENT;tc_browser_options options={1,0};for(int i=1;i<argc;i++){if(!strcmp(argv[i],"--hidden"))options.visible=0;else if(!strncmp(argv[i],"--frames=",9))options.frame_limit=(size_t)strtoull(argv[i]+9,NULL,10);else path=argv[i];}
    char *source=read_file(path);if(!source){fprintf(stderr,"Unable to read T_Caret document: %s\n",path);return EXIT_FAILURE;}tc_document document;tc_error error;if(!tc_parse_document(source,&document,&error)){fprintf(stderr,"T_Caret parse error at %zu:%zu: %s\n",error.line,error.column,error.message);free(source);return EXIT_FAILURE;}free(source);int ok=tc_browser_run(&document,&options,&error);if(!ok)fprintf(stderr,"T_Caret browser error: %s\n",error.message);tc_document_free(&document);return ok?EXIT_SUCCESS:EXIT_FAILURE;
}
