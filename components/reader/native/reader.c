#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <iconv.h>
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
static JSValue js_decode_gbk(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) {
 size_t input_len = 0, output_cap, output_len;
 uint8_t *input; char *output, *in_ptr, *out_ptr; size_t in_left, out_left;
 iconv_t converter; JSValue result; (void)this_val;
 if (argc < 1) return JS_ThrowTypeError(ctx, "decodeGbk requires an ArrayBuffer");
 input = JS_GetArrayBuffer(ctx, &input_len, argv[0]);
 if (!input && input_len != 0) return JS_ThrowTypeError(ctx, "decodeGbk expects an ArrayBuffer");
 if (input_len > 64UL * 1024UL * 1024UL) return JS_ThrowRangeError(ctx, "decodeGbk input exceeds 64 MiB");
 if (input_len > (SIZE_MAX - 16) / 3) return JS_ThrowRangeError(ctx, "decodeGbk input is too large");
 output_cap = input_len * 3 + 16;
 output = (char *)malloc(output_cap ? output_cap : 16);
 if (!output) return JS_ThrowOutOfMemory(ctx);
 converter = iconv_open("UTF-8", "GBK");
 if (converter == (iconv_t)-1) { free(output); return JS_ThrowTypeError(ctx, "GBK converter unavailable"); }
 in_ptr = (char *)input; in_left = input_len; out_ptr = output; out_left = output_cap;
 while (in_left > 0) {
   size_t converted = iconv(converter, &in_ptr, &in_left, &out_ptr, &out_left);
   if (converted != (size_t)-1) break;
   if (errno == E2BIG) break;
   if (errno == EILSEQ || errno == EINVAL) {
     if (out_left < 3) break;
     *out_ptr++ = (char)0xEF; *out_ptr++ = (char)0xBF; *out_ptr++ = (char)0xBD;
     out_left -= 3; in_ptr++; in_left--;
     (void)iconv(converter, NULL, NULL, NULL, NULL);
     continue;
   }
   break;
 }
 output_len = (size_t)(out_ptr - output);
 iconv_close(converter);
 result = JS_NewStringLen(ctx, output, output_len);
 free(output);
 return result;
}
static int module_init(JSContext *ctx,JSModuleDef *m){
 JSValue api=JS_NewObject(ctx);
 JS_SetPropertyStr(ctx,api,"readBinary",JS_NewCFunction(ctx,js_read_binary,"readBinary",1));
 JS_SetPropertyStr(ctx,api,"decodeGbk",JS_NewCFunction(ctx,js_decode_gbk,"decodeGbk",1));
 JS_SetModuleExport(ctx,m,"default",api);
 JS_SetModuleExport(ctx,m,"readBinary",JS_NewCFunction(ctx,js_read_binary,"readBinary",1));
 JS_SetModuleExport(ctx,m,"decodeGbk",JS_NewCFunction(ctx,js_decode_gbk,"decodeGbk",1)); return 0;
}
static JSModuleDef *module_load(JSContext *ctx,const char *name){
 if(strcmp(name,"reader_native")!=0)return NULL;
 JSModuleDef *m=JS_NewCModule(ctx,name,module_init); if(!m)return NULL;
 JS_AddModuleExport(ctx,m,"default"); JS_AddModuleExport(ctx,m,"readBinary"); JS_AddModuleExport(ctx,m,"decodeGbk"); return m;
}
__attribute__((visibility("default"))) void custom_init_jsapis(void){registerCModuleLoader("reader_native",module_load);}
