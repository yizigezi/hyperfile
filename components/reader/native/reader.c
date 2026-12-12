#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "quickjs.h"
typedef JSModuleDef *(*LoadCModuleFunction)(JSContext *, const char *);
extern void registerCModuleLoader(const char *, LoadCModuleFunction);
static JSValue js_read_binary(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
 const char *path; FILE *fp; long size; unsigned char *buffer; JSValue result; (void)this_val;
 if(argc<1) return JS_ThrowTypeError(ctx,"readBinary requires a file path");
 path=JS_ToCString(ctx,argv[0]); if(!path) return JS_EXCEPTION;
 fp=fopen(path,"rb"); if(!fp){JS_FreeCString(ctx,path);return JS_ThrowTypeError(ctx,"readBinary fopen failed");}
 JS_FreeCString(ctx,path);
 if(fseek(fp,0,SEEK_END)!=0||(size=ftell(fp))<0||fseek(fp,0,SEEK_SET)!=0){fclose(fp);return JS_ThrowTypeError(ctx,"readBinary seek failed");}
 if((unsigned long)size>64UL*1024UL*1024UL){fclose(fp);return JS_ThrowRangeError(ctx,"readBinary file exceeds 64 MiB limit");}
 buffer=(unsigned char*)malloc(size?(size_t)size:1); if(!buffer){fclose(fp);return JS_ThrowOutOfMemory(ctx);}
 if(size&&fread(buffer,1,(size_t)size,fp)!=(size_t)size){free(buffer);fclose(fp);return JS_ThrowTypeError(ctx,"readBinary fread failed");}
 fclose(fp); result=JS_NewArrayBufferCopy(ctx,buffer,(size_t)size); free(buffer); return result;
}
static int module_init(JSContext *ctx,JSModuleDef *m){
 JSValue api=JS_NewObject(ctx);
 JS_SetPropertyStr(ctx,api,"readBinary",JS_NewCFunction(ctx,js_read_binary,"readBinary",1));
 JS_SetModuleExport(ctx,m,"default",api);
 JS_SetModuleExport(ctx,m,"readBinary",JS_NewCFunction(ctx,js_read_binary,"readBinary",1)); return 0;
}
static JSModuleDef *module_load(JSContext *ctx,const char *name){
 if(strcmp(name,"reader_native")!=0)return NULL;
 JSModuleDef *m=JS_NewCModule(ctx,name,module_init); if(!m)return NULL;
 JS_AddModuleExport(ctx,m,"default"); JS_AddModuleExport(ctx,m,"readBinary"); return m;
}
__attribute__((visibility("default"))) void custom_init_jsapis(void){registerCModuleLoader("reader_native",module_load);}
