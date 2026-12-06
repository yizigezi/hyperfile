/*
 * HyperFile native EPUB text extractor.
 * ZIP central-directory + stored/deflate entries, OPF spine, XHTML text.
 * SPDX-License-Identifier: AGPL-3.0
 */
#define _GNU_SOURCE
#include "epub_parser.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "miniz.h"

#define EPUB_MAX_ARCHIVE (64u * 1024u * 1024u)
#define EPUB_MAX_ENTRY  (32u * 1024u * 1024u)
#define EPUB_MAX_TEXT   (8u * 1024u * 1024u)

typedef struct { char *name; uint32_t csize, usize, offset; uint16_t method; } ZipEntry;
typedef struct { char *p; size_t n, cap; } Buffer;
typedef struct { char *id, *path, *media; } ManifestItem;

static uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const unsigned char *p) { return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }
static char *dup_n(const char *s, size_t n) { char *p=(char*)malloc(n+1); if(p){memcpy(p,s,n);p[n]=0;} return p; }
static int append(Buffer *b, const char *s, size_t n) {
    if (n > EPUB_MAX_TEXT || b->n > EPUB_MAX_TEXT-n) return -1;
    if (b->n+n+1>b->cap) { size_t c=b->cap?b->cap:4096; while(c<b->n+n+1)c*=2; if(c>EPUB_MAX_TEXT+1)c=EPUB_MAX_TEXT+1; char *p=(char*)realloc(b->p,c); if(!p)return -1;b->p=p;b->cap=c; }
    memcpy(b->p+b->n,s,n);b->n+=n;b->p[b->n]=0;return 0;
}
static void set_error(char **e,const char *s){if(e){free(*e);*e=strdup(s);}}
static int read_file(const char *path,unsigned char **out,size_t *len,char **err){
    FILE *f=fopen(path,"rb"); long n; unsigned char *p;
    if(!f){set_error(err,strerror(errno));return -1;}
    if(fseek(f,0,SEEK_END)||((n=ftell(f))<0)||fseek(f,0,SEEK_SET)){fclose(f);set_error(err,"EPUB file seek failed");return -1;}
    if((unsigned long)n>EPUB_MAX_ARCHIVE){fclose(f);set_error(err,"EPUB archive exceeds 64 MiB");return -1;}
    p=(unsigned char*)malloc(n?(size_t)n:1);if(!p){fclose(f);set_error(err,"out of memory");return -1;}
    if(n&&fread(p,1,(size_t)n,f)!=(size_t)n){free(p);fclose(f);set_error(err,"EPUB file read failed");return -1;}
    fclose(f);*out=p;*len=(size_t)n;return 0;
}
static int zip_entries(const unsigned char *b,size_t n,ZipEntry **out,size_t *count,char **err){
    size_t start=n>65557?n-65557:0, eocd=n;
    for(size_t i=n>=22?n-22:0;;i--){if(i+22<=n&&rd32(b+i)==0x06054b50){eocd=i;break;}if(i==start)break;}
    if(eocd==n||eocd+22>n){set_error(err,"ZIP end record not found");return -1;}
    uint16_t total=rd16(b+eocd+10);uint32_t cdsize=rd32(b+eocd+12),cdoff=rd32(b+eocd+16);
    if(total==0xffff||cdsize==0xffffffffu||cdoff==0xffffffffu||cdoff+cdsize>n){set_error(err,"ZIP64 or invalid central directory");return -1;}
    ZipEntry *v=(ZipEntry*)calloc(total?total:1,sizeof(*v));if(!v){set_error(err,"out of memory");return -1;}
    size_t p=cdoff,k=0;
    while(k<total&&p+46<=n&&rd32(b+p)==0x02014b50){
        uint16_t nl=rd16(b+p+28),el=rd16(b+p+30),cl=rd16(b+p+32);size_t end=p+46u+nl+el+cl;
        if(end>n){set_error(err,"bad ZIP directory entry");goto fail;}
        v[k].method=rd16(b+p+10);v[k].csize=rd32(b+p+20);v[k].usize=rd32(b+p+24);v[k].offset=rd32(b+p+42);v[k].name=dup_n((const char*)b+p+46,nl);
        if(!v[k].name)goto oom;k++;p=end;
    }
    if(k!=total){set_error(err,"incomplete ZIP directory");goto fail;}*out=v;*count=k;return 0;
oom:set_error(err,"out of memory");
fail:for(size_t i=0;i<k;i++)free(v[i].name);free(v);return -1;
}
static ZipEntry *find_entry(ZipEntry *v,size_t n,const char *name){for(size_t i=0;i<n;i++)if(!strcmp(v[i].name,name))return &v[i];return NULL;}
static int zip_read(const unsigned char *b,size_t n,ZipEntry *z,unsigned char **out,size_t *olen,char **err){
    if(z->usize>EPUB_MAX_ENTRY){set_error(err,"EPUB entry exceeds 32 MiB");return -1;}
    if((size_t)z->offset+30>n||rd32(b+z->offset)!=0x04034b50){set_error(err,"invalid ZIP local header");return -1;}
    size_t p=(size_t)z->offset+30+rd16(b+z->offset+26)+rd16(b+z->offset+28);
    if(p+z->csize>n){set_error(err,"ZIP entry data out of range");return -1;}
    unsigned char *o=(unsigned char*)malloc(z->usize?z->usize:1);if(!o){set_error(err,"out of memory");return -1;}
    if(z->method==0){if(z->csize!=z->usize){free(o);set_error(err,"stored ZIP size mismatch");return -1;}memcpy(o,b+p,z->usize);}
    else if(z->method==8){mz_stream s;memset(&s,0,sizeof(s));s.next_in=(const unsigned char*)(b+p);s.avail_in=z->csize;s.next_out=o;s.avail_out=z->usize;
        if(mz_inflateInit2(&s,-MZ_DEFAULT_WINDOW_BITS)!=MZ_OK){free(o);set_error(err,"inflate init failed");return -1;}
        int rc=mz_inflate(&s,MZ_FINISH);mz_inflateEnd(&s);if(rc!=MZ_STREAM_END||s.total_out!=z->usize){free(o);set_error(err,"ZIP deflate failed");return -1;}}
    else {free(o);set_error(err,"unsupported ZIP compression method");return -1;}
    *out=o;*olen=z->usize;return 0;
}
static char *attr(const char *tag,const char *key){
    size_t kl=strlen(key);const char *p=tag;
    while((p=strstr(p,key))){if((p==tag||p[-1]==' '||p[-1]=='\t')&&p[kl]=='='){p+=kl+1;if(*p=='"'||*p=='\''){char q=*p++;const char *e=strchr(p,q);return e?dup_n(p,(size_t)(e-p)):NULL;}}p+=kl;}
    return NULL;
}
static char *resolve_path(const char *base,const char *rel){
    char tmp[2048],clean[2048];size_t rl=strcspn(rel,"?#");if(rl>=sizeof(clean))return NULL;memcpy(clean,rel,rl);clean[rl]=0;
    if(clean[0]=='/')snprintf(tmp,sizeof(tmp),"%s",clean+1);else snprintf(tmp,sizeof(tmp),"%s%s",base,clean);
    char *parts[256];int count=0;char *copy=strdup(tmp),*save=NULL,*tok;if(!copy)return NULL;
    for(tok=strtok_r(copy,"/",&save);tok&&count<256;tok=strtok_r(NULL,"/",&save)){if(!strcmp(tok,".")||!*tok)continue;if(!strcmp(tok,"..")){if(count)count--;continue;}parts[count++]=tok;}
    Buffer b={0};for(int i=0;i<count;i++){if(i)append(&b,"/",1);append(&b,parts[i],strlen(parts[i]));}free(copy);return b.p?b.p:strdup("");
}
static int xml_text(Buffer *b,const char *s,size_t n){
    for(size_t i=0;i<n;){if(s[i]=='&'){const char *e=memchr(s+i,';',n-i);if(e){size_t l=(size_t)(e-(s+i));const char *r=NULL;size_t rn=0;
        if(l==4&&!memcmp(s+i,"&amp;",5)){r="&";rn=1;}else if(l==3&&!memcmp(s+i,"&lt;",4)){r="<";rn=1;}else if(l==3&&!memcmp(s+i,"&gt;",4)){r=">";rn=1;}else if(l==5&&!memcmp(s+i,"&quot;",6)){r="\"";rn=1;}else if(l==5&&!memcmp(s+i,"&apos;",6)){r="'";rn=1;}
        if(r){if(append(b,r,rn))return -1;i+=l+1;continue;}}}
        if(append(b,s+i,1))return -1;i++;
    }return 0;
}
static char *extract_html_title(const char *html) {
    const char *p=strstr(html,"<title");
    if(!p)p=strstr(html,"<TITLE");
    if(!p)return NULL;
    p=strchr(p,'>');if(!p)return NULL;p++;
    const char *e=strstr(p,"</title>");if(!e)e=strstr(p,"</TITLE>");
    if(!e)return NULL;
    Buffer b={0};if(xml_text(&b,p,(size_t)(e-p))){free(b.p);return NULL;}
    if(b.p){for(size_t i=0;i<b.n;i++)if(b.p[i]=='\n'||b.p[i]=='\r')b.p[i]=' ';}
    return b.p;
}
static int html_to_text(const char *html,Buffer *out){
    int skip=0,head=0;const char *p=html;
    while(*p){
        if(*p=='<'){
            const char *e=strchr(p,'>');if(!e)break;
            char tag[64];size_t k=0;const char *q=p+1;
            if(*q=='/'){tag[k++]='/';q++;}
            while(*q&&*q!='>'&&*q!='/'&&*q!=' '&&*q!='\t'&&k<sizeof(tag)-1){tag[k++]=*q++;}tag[k]=0;
            if(!strcmp(tag,"head"))head=1;
            if(!strcmp(tag,"/head"))head=0;
            if(!strcmp(tag,"script")||!strcmp(tag,"style"))skip=1;
            if(!strcmp(tag,"/script")||!strcmp(tag,"/style"))skip=0;
            if(!skip&&!head&&(!strcmp(tag,"p")||!strcmp(tag,"/p")||!strcmp(tag,"br")||!strcmp(tag,"/div")||!strcmp(tag,"/h1")||!strcmp(tag,"/h2")||!strcmp(tag,"/h3")||!strcmp(tag,"/li")||!strcmp(tag,"/section")||!strcmp(tag,"/article"))){
                if(out->n&&out->p[out->n-1]!='\n'&&append(out,"\n",1))return -1;
            }
            p=e+1;
        }else{
            const char *e=strchr(p,'<');size_t l=e?(size_t)(e-p):strlen(p);
            if(!skip&&!head&&xml_text(out,p,l))return -1;
            p+=l;
        }
    }
    return 0;
}
char *hf_epub_parse_file(const char *path,char **title_out,char **error_out){
    unsigned char *b=NULL;size_t n=0,ec=0;ZipEntry *entries=NULL;Buffer text={0};char *title=NULL,*opfpath=NULL;ManifestItem *items=NULL;size_t itemn=0;
    if(title_out)*title_out=NULL;if(error_out)*error_out=NULL;
    if(read_file(path,&b,&n,error_out))goto fail;
    if(zip_entries(b,n,&entries,&ec,error_out))goto fail;
    ZipEntry *container=find_entry(entries,ec,"META-INF/container.xml");if(!container){set_error(error_out,"EPUB container.xml missing");goto fail;}
    unsigned char *raw=NULL;size_t rawlen=0;if(zip_read(b,n,container,&raw,&rawlen,error_out))goto fail;
    char *root=attr((char*)raw,"full-path");free(raw);if(!root){set_error(error_out,"EPUB rootfile path missing");goto fail;}opfpath=root;
    char *slash=strrchr(opfpath,'/');char base[1024]="";if(slash){size_t l=(size_t)(slash-opfpath+1);if(l>=sizeof(base)){set_error(error_out,"OPF path too long");goto fail;}memcpy(base,opfpath,l);base[l]=0;}
    ZipEntry *opf=find_entry(entries,ec,opfpath);if(!opf){set_error(error_out,"EPUB OPF not found");goto fail;}
    if(zip_read(b,n,opf,&raw,&rawlen,error_out))goto fail;
    char *xml=(char*)malloc(rawlen+1);if(!xml){free(raw);set_error(error_out,"out of memory");goto fail;}memcpy(xml,raw,rawlen);xml[rawlen]=0;free(raw);
    const char *meta=strstr(xml,"<dc:title");if(meta){const char *a=strchr(meta,'>'),*e=a?strstr(a,"</dc:title>"):NULL;if(a&&e){Buffer tb={0};xml_text(&tb,a+1,(size_t)(e-a-1));title=tb.p;}}
    items=(ManifestItem*)calloc(2048,sizeof(*items));if(!items){free(xml);set_error(error_out,"out of memory");goto fail;}
    const char *p=strstr(xml,"<manifest");p=p?strchr(p,'>'):NULL;if(p)p++;
    while(p&&(p=strstr(p,"<item"))&&itemn<2048){const char *e=strchr(p,'>');if(!e)break;char *tag=dup_n(p,(size_t)(e-p+1));if(!tag)break;
        items[itemn].id=attr(tag,"id");items[itemn].path=attr(tag,"href");items[itemn].media=attr(tag,"media-type");free(tag);
        if(items[itemn].id&&items[itemn].path){char *resolved=resolve_path(base,items[itemn].path);free(items[itemn].path);items[itemn].path=resolved;itemn++;}else{free(items[itemn].id);free(items[itemn].path);free(items[itemn].media);}
        p=e+1;if(!strncmp(p,"/manifest",9))break;
    }
    const char *sp=strstr(xml,"<spine");sp=sp?strchr(sp,'>'):NULL;if(sp)sp++;
    int chapter=0;
    while(sp&&(sp=strstr(sp,"<itemref"))){const char *e=strchr(sp,'>');if(!e)break;char *tag=dup_n(sp,(size_t)(e-sp+1));char *id=tag?attr(tag,"idref"):NULL;free(tag);sp=e+1;if(!id)continue;
        ManifestItem *it=NULL;for(size_t i=0;i<itemn;i++)if(!strcmp(items[i].id,id)){it=&items[i];break;}free(id);if(!it||!it->path||!it->media||(!strstr(it->media,"xhtml")&&!strstr(it->media,"html")))continue;
        ZipEntry *ze=find_entry(entries,ec,it->path);if(!ze)continue;if(zip_read(b,n,ze,&raw,&rawlen,error_out))goto fail;
        char *html=(char*)malloc(rawlen+1);if(!html){free(raw);set_error(error_out,"out of memory");goto fail;}memcpy(html,raw,rawlen);html[rawlen]=0;free(raw);
        char *ctitle=extract_html_title(html);Buffer chapterbuf={0};html_to_text(html,&chapterbuf);free(html);if(!chapterbuf.p||chapterbuf.n){while(chapterbuf.n&&chapterbuf.p[chapterbuf.n-1]=='\n')chapterbuf.p[--chapterbuf.n]=0;if(chapterbuf.n){char head[512];snprintf(head,sizeof(head),"%sChapter %d: %.400s\n",text.n?"\n\n":"",++chapter,ctitle?ctitle:"");append(&text,head,strlen(head));append(&text,chapterbuf.p,chapterbuf.n);}}
        free(ctitle);free(chapterbuf.p);if(text.n>EPUB_MAX_TEXT){set_error(error_out,"EPUB text exceeds 8 MiB");goto fail;}
    }
    free(xml);if(!text.n){set_error(error_out,"EPUB contains no readable spine text");goto fail;}
    if(title_out)*title_out=title;else free(title);title=NULL;
    for(size_t i=0;i<itemn;i++){free(items[i].id);free(items[i].path);free(items[i].media);}free(items);free(opfpath);for(size_t i=0;i<ec;i++)free(entries[i].name);free(entries);free(b);return text.p;
fail:
    free(raw);free(text.p);free(title);free(opfpath);if(items){for(size_t i=0;i<itemn;i++){free(items[i].id);free(items[i].path);free(items[i].media);}free(items);}if(entries){for(size_t i=0;i<ec;i++)free(entries[i].name);free(entries);}free(b);return NULL;
}