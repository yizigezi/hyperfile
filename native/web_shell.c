/*
 * HyperFile authenticated WebSocket terminal backed by /bin/bash and a PTY.
 * One concurrent shell session is allowed. The existing device access code
 * is required as the first WebSocket message; Origin must match Host.
 *
 * SPDX-License-Identifier: AGPL-3.0
 */
#define _GNU_SOURCE
#include "web_shell.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define SHELL_TOKEN_FILE "/tmp/hyperfile-update.token"
#define SHELL_PATH "/bin/bash"
#define SHELL_MAX_FRAME 4096
#define SHELL_SESSION_LIMIT 1
#define AUTH_FAILURE_LIMIT 5
#define AUTH_WINDOW_SECONDS 60

static pthread_mutex_t g_shell_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_shell_sessions;

typedef struct {
    char ip[INET_ADDRSTRLEN];
    time_t since;
    unsigned failures;
} AuthFailure;

static AuthFailure g_auth_failures[16];

static int send_all(int fd, const void *data, size_t length)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t done = 0;
    while (done < length) {
        ssize_t n = send(fd, p + done, length - done,
#ifdef MSG_NOSIGNAL
                         MSG_NOSIGNAL
#else
                         0
#endif
        );
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int recv_all(int fd, void *data, size_t length)
{
    unsigned char *p = (unsigned char *)data;
    size_t done = 0;
    while (done < length) {
        ssize_t n = recv(fd, p + done, length - done, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int get_header(const char *headers, const char *name, char *out, size_t cap)
{
    size_t nlen = strlen(name);
    const char *p = strstr(headers, "\r\n");
    if (!p) return 0;
    p += 2;
    while (*p) {
        const char *end = strstr(p, "\r\n");
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len > nlen && strncasecmp(p, name, nlen) == 0 && p[nlen] == ':') {
            const char *v = p + nlen + 1;
            while (*v == ' ' || *v == '\t') ++v;
            size_t amount = len - (size_t)(v - p);
            if (amount >= cap) amount = cap - 1;
            memcpy(out, v, amount);
            out[amount] = 0;
            while (amount && (out[amount - 1] == ' ' || out[amount - 1] == '\t'))
                out[--amount] = 0;
            return 1;
        }
        if (!end) break;
        p = end + 2;
    }
    return 0;
}

static int origin_matches_host(const char *headers)
{
    char host[256] = "", origin[512] = "";
    char *authority;
    if (!get_header(headers, "Host", host, sizeof(host)) ||
        !get_header(headers, "Origin", origin, sizeof(origin))) return 0;
    if (strncmp(origin, "http://", 7) == 0) authority = origin + 7;
    else if (strncmp(origin, "https://", 8) == 0) authority = origin + 8;
    else return 0;
    char *slash = strchr(authority, '/');
    if (slash) *slash = 0;
    return strcasecmp(authority, host) == 0;
}

static uint32_t rol32(uint32_t v, unsigned n) { return (v << n) | (v >> (32 - n)); }

static void sha1(const unsigned char *data, size_t length, unsigned char out[20])
{
    uint32_t h0=0x67452301U,h1=0xefcdab89U,h2=0x98badcfeU,h3=0x10325476U,h4=0xc3d2e1f0U;
    size_t padded = ((length + 9 + 63) / 64) * 64;
    unsigned char *msg = (unsigned char *)calloc(1, padded);
    if (!msg) { memset(out, 0, 20); return; }
    memcpy(msg, data, length);
    msg[length] = 0x80;
    uint64_t bits = (uint64_t)length * 8;
    for (int i=0;i<8;i++) msg[padded-1-i]=(unsigned char)(bits>>(i*8));
    for (size_t off=0; off<padded; off+=64) {
        uint32_t w[80];
        for (int i=0;i<16;i++) {
            const unsigned char *p=msg+off+i*4;
            w[i]=((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
        }
        for (int i=16;i<80;i++) w[i]=rol32(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
        uint32_t a=h0,b=h1,c=h2,d=h3,e=h4;
        for (int i=0;i<80;i++) {
            uint32_t f,k;
            if(i<20){f=(b&c)|((~b)&d);k=0x5a827999U;}
            else if(i<40){f=b^c^d;k=0x6ed9eba1U;}
            else if(i<60){f=(b&c)|(b&d)|(c&d);k=0x8f1bbcdcU;}
            else{f=b^c^d;k=0xca62c1d6U;}
            uint32_t t=rol32(a,5)+f+e+k+w[i];e=d;d=c;c=rol32(b,30);b=a;a=t;
        }
        h0+=a;h1+=b;h2+=c;h3+=d;h4+=e;
    }
    free(msg);
    uint32_t h[5]={h0,h1,h2,h3,h4};
    for(int i=0;i<5;i++)for(int j=0;j<4;j++)out[i*4+j]=(unsigned char)(h[i]>>(24-j*8));
}

static void base64(const unsigned char *in, size_t n, char *out)
{
    static const char table[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i=0,o=0;
    while(i<n){
        uint32_t v=(uint32_t)in[i++]<<16;
        int have2=i<n;
        if(have2)v|=(uint32_t)in[i++]<<8;
        int have3=i<n;
        if(have3)v|=in[i++];
        out[o++]=table[(v>>18)&63];out[o++]=table[(v>>12)&63];
        out[o++]=have2?table[(v>>6)&63]:'=';
        out[o++]=have3?table[v&63]:'=';
    }
    out[o]=0;
}

static int websocket_handshake(int fd, const char *key)
{
    char material[320], accept[64], response[512];
    unsigned char digest[20];
    if (!key[0] || strlen(key) > 128) return -1;
    snprintf(material,sizeof(material),"%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11",key);
    sha1((const unsigned char *)material,strlen(material),digest);
    base64(digest,sizeof(digest),accept);
    int n=snprintf(response,sizeof(response),
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Accept: %s\r\n"
        "Cache-Control: no-store\r\n\r\n",accept);
    return n>0 && (size_t)n<sizeof(response) ? send_all(fd,response,(size_t)n) : -1;
}

static int websocket_send(int fd, unsigned opcode, const void *payload, size_t length)
{
    unsigned char head[10]; size_t n=0;
    head[n++]=(unsigned char)(0x80|(opcode&0x0f));
    if(length<126) head[n++]=(unsigned char)length;
    else if(length<=65535){head[n++]=126;head[n++]=(unsigned char)(length>>8);head[n++]=(unsigned char)length;}
    else return -1;
    if(send_all(fd,head,n)!=0)return -1;
    return length?send_all(fd,payload,length):0;
}

/* Returns payload length, -1 on disconnect/protocol error. */
static int websocket_read(int fd, unsigned char *out, size_t cap, unsigned *opcode)
{
    unsigned char h[2], ext[8], mask[4];
    if(recv_all(fd,h,2)!=0)return -1;
    *opcode=h[0]&0x0f;
    if((h[0]&0x70)!=0 || !(h[1]&0x80))return -1; /* no extensions; browser frames must be masked */
    uint64_t len=h[1]&0x7f;
    if(len==126){if(recv_all(fd,ext,2)!=0)return -1;len=((uint64_t)ext[0]<<8)|ext[1];}
    else if(len==127){if(recv_all(fd,ext,8)!=0)return -1;len=0;for(int i=0;i<8;i++)len=(len<<8)|ext[i];}
    if(len>cap || len>SHELL_MAX_FRAME)return -1;
    if(recv_all(fd,mask,4)!=0)return -1;
    if(len && recv_all(fd,out,(size_t)len)!=0)return -1;
    for(size_t i=0;i<(size_t)len;i++)out[i]^=mask[i&3];
    return (int)len;
}

static int read_access_code(char *out, size_t cap)
{
    int fd=open(SHELL_TOKEN_FILE,O_RDONLY|O_CLOEXEC);
    if(fd<0)return -1;
    ssize_t n=read(fd,out,cap-1);int saved=errno;close(fd);errno=saved;
    if(n<=0)return -1;
    out[n]=0;out[strcspn(out,"\r\n")]=0;
    return 0;
}

static int auth_allowed(const char *ip, int failed)
{
    time_t now=time(NULL);int allowed=1;
    pthread_mutex_lock(&g_shell_lock);
    AuthFailure *slot=NULL,*oldest=&g_auth_failures[0];
    for(size_t i=0;i<sizeof(g_auth_failures)/sizeof(g_auth_failures[0]);i++){
        if(strcmp(g_auth_failures[i].ip,ip)==0){slot=&g_auth_failures[i];break;}
        if(!g_auth_failures[i].ip[0])oldest=&g_auth_failures[i];
        else if(g_auth_failures[i].since<oldest->since)oldest=&g_auth_failures[i];
    }
    if(!slot)slot=oldest;
    if(strcmp(slot->ip,ip)!=0 || now-slot->since>=AUTH_WINDOW_SECONDS){
        snprintf(slot->ip,sizeof(slot->ip),"%s",ip);slot->since=now;slot->failures=0;
    }
    if(failed==1 && slot->failures<AUTH_FAILURE_LIMIT)slot->failures++;
    else if(failed==2)slot->failures=0;
    if(slot->failures>=AUTH_FAILURE_LIMIT)allowed=0;
    pthread_mutex_unlock(&g_shell_lock);
    return allowed;
}

static int shell_auth(int fd, const char *ip)
{
    unsigned char payload[SHELL_MAX_FRAME+1];unsigned opcode=0;
    int n=websocket_read(fd,payload,SHELL_MAX_FRAME,&opcode);
    if(n<0 || opcode!=1)return 0;
    payload[n]=0;
    char expected[64]="";
    if(!auth_allowed(ip,0))return 0;
    int valid=read_access_code(expected,sizeof(expected))==0 &&
              (size_t)n==strlen(expected);
    if(valid){
        unsigned char diff=0;
        for(size_t i=0;i<strlen(expected);i++)diff|=(unsigned char)(payload[i]^(unsigned char)expected[i]);
        valid=diff==0;
    }
    if(!valid){auth_allowed(ip,1);websocket_send(fd,1,"HF_AUTH_FAIL",12);return 0;}
    auth_allowed(ip,2);
    return websocket_send(fd,1,"HF_AUTH_OK",10)==0;
}

static int pty_start(int *master_out, pid_t *pid_out)
{
    int master=-1,slave=-1;char *name;pid_t pid;
    struct rlimit fd_limit;rlim_t max_fd=1024;
    if(getrlimit(RLIMIT_NOFILE,&fd_limit)==0&&fd_limit.rlim_cur<max_fd)max_fd=fd_limit.rlim_cur;
    if(max_fd>4096)max_fd=4096;
    master=posix_openpt(O_RDWR|O_NOCTTY|O_NONBLOCK);
    if(master<0)return -1;
    if(grantpt(master)!=0||unlockpt(master)!=0||(name=ptsname(master))==NULL){int e=errno;close(master);errno=e;return -1;}
    slave=open(name,O_RDWR|O_NOCTTY);
    if(slave<0){int e=errno;close(master);errno=e;return -1;}
    struct winsize ws;memset(&ws,0,sizeof(ws));ws.ws_col=100;ws.ws_row=30;
    (void)ioctl(slave,TIOCSWINSZ,&ws);
    pid=fork();
    if(pid<0){int e=errno;close(slave);close(master);errno=e;return -1;}
    if(pid==0){
        close(master);
        if(setsid()<0)_exit(126);
        (void)ioctl(slave,TIOCSCTTY,0);
        (void)dup2(slave,STDIN_FILENO);(void)dup2(slave,STDOUT_FILENO);(void)dup2(slave,STDERR_FILENO);
        if(slave>STDERR_FILENO)close(slave);
        /* Do not leak the HTTP listener, control socket, or WebSocket fd into bash. */
        for(int inherited=3;inherited<(int)max_fd;inherited++)close(inherited);
        char *const argv[]={(char *)"bash",(char *)"--noprofile",(char *)"--norc",(char *)"-i",NULL};
        char *const envp[]={(char *)"TERM=xterm",(char *)"PATH=/usr/bin:/bin:/usr/sbin:/sbin",(char *)"HOME=/userdisk",NULL};
        execve(SHELL_PATH,argv,envp);
        _exit(127);
    }
    close(slave);*master_out=master;*pid_out=pid;return 0;
}

static void stop_shell(pid_t pid)
{
    int status;
    if(pid<=0)return;
    (void)kill(-pid,SIGTERM);
    for(int i=0;i<10;i++){
        pid_t r=waitpid(pid,&status,WNOHANG);
        if(r==pid|| (r<0&&errno==ECHILD))return;
        usleep(100000);
    }
    (void)kill(-pid,SIGKILL);
    while(waitpid(pid,&status,0)<0&&errno==EINTR){}
}

typedef struct { int fd; char key[160]; char ip[INET_ADDRSTRLEN]; } ShellArgs;

static void *shell_worker(void *opaque)
{
    ShellArgs *args=(ShellArgs *)opaque;int fd=args->fd;char key[160],ip[INET_ADDRSTRLEN];
    snprintf(key,sizeof(key),"%s",args->key);snprintf(ip,sizeof(ip),"%s",args->ip);free(args);
    int master=-1;pid_t child=-1;int done=0;
    if(websocket_handshake(fd,key)!=0)goto cleanup;
    struct timeval auth_tv={5,0};(void)setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&auth_tv,sizeof(auth_tv));
    if(!shell_auth(fd,ip))goto cleanup;
    struct timeval tv={600,0};(void)setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv));
    if(pty_start(&master,&child)!=0){
        websocket_send(fd,1,"bash PTY startup failed",23);
        goto cleanup;
    }
    while(!done){
        struct pollfd p[2]={{fd,POLLIN,0},{master,POLLIN,0}};
        int rc=poll(p,2,250);
        if(rc<0&&errno==EINTR)continue;
        if(rc<0)break;
        if(p[0].revents&(POLLERR|POLLHUP|POLLNVAL))break;
        if(p[0].revents&POLLIN){
            unsigned char input[SHELL_MAX_FRAME+1];unsigned op=0;int n=websocket_read(fd,input,SHELL_MAX_FRAME,&op);
            if(n<0)break;
            if(op==8){(void)websocket_send(fd,8,input,(size_t)n);break;}
            if(op==9){(void)websocket_send(fd,10,input,(size_t)n);continue;}
            if(op!=1&&op!=2)continue;
            if(n>0){
                size_t off=0;
                while(off<(size_t)n){
                    ssize_t w=write(master,input+off,(size_t)n-off);
                    if(w<0&&errno==EINTR)continue;
                    if(w<0&&(errno==EAGAIN||errno==EWOULDBLOCK)){
                        struct pollfd q={master,POLLOUT,0};if(poll(&q,1,1000)>0)continue;
                    }
                    if(w<=0){done=1;break;}off+=(size_t)w;
                }
            }
        }
        if(p[1].revents&(POLLERR|POLLHUP|POLLNVAL))break;
        if(p[1].revents&POLLIN){
            unsigned char output[2048];ssize_t n=read(master,output,sizeof(output));
            if(n>0){if(websocket_send(fd,2,output,(size_t)n)!=0)break;}
            else if(n<0&&errno!=EINTR&&errno!=EAGAIN&&errno!=EWOULDBLOCK)break;
        }
        if(child>0){int status;pid_t r=waitpid(child,&status,WNOHANG);if(r==child){child=-1;break;}}
    }
cleanup:
    if(master>=0)close(master);
    if(child>0)stop_shell(child);
    close(fd);
    pthread_mutex_lock(&g_shell_lock);if(g_shell_sessions>0)g_shell_sessions--;pthread_mutex_unlock(&g_shell_lock);
    return NULL;
}

void hf_shell_serve_page(int fd)
{
    static const char page[] =
"<!doctype html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>HyperFile Shell</title><style>"
":root{color-scheme:dark;font:14px system-ui;background:#111;color:#eee}*{box-sizing:border-box}body{margin:0}header{height:58px;padding:0 22px;display:flex;align-items:center;justify-content:space-between;background:#202020;border-bottom:1px solid #333}a{color:#ff9cbd;text-decoration:none;margin-left:16px}main{max-width:1100px;margin:22px auto;padding:0 16px}.card{background:#1d1d1d;border:1px solid #383838;border-radius:12px;padding:14px;margin-bottom:12px}.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}input,button{border:1px solid #444;border-radius:8px;background:#292929;color:#eee;padding:10px;font:inherit}input{min-width:220px;flex:1}button{cursor:pointer}button.primary{background:#ff7da8;color:#24151b;border:0;font-weight:650}button:disabled{opacity:.45;cursor:default}#status{color:#aaa;margin-left:6px}#output{height:min(62vh,560px);min-height:260px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere;background:#080808;border:1px solid #333;border-radius:8px;padding:14px;color:#ddd;font:13px/1.5 ui-monospace,monospace}#command{width:100%;margin-top:10px}small{color:#999;line-height:1.6;display:block;margin-top:8px}</style></head><body>"
"<header><b>HyperFile / Shell</b><nav><a href=\"/\">文件管理</a><a href=\"/about\">关于</a></nav></header><main>"
"<section class=\"card\"><div class=\"row\"><input id=\"token\" type=\"password\" inputmode=\"numeric\" maxlength=\"12\" placeholder=\"设备上显示的访问验证码\"><button id=\"connect\" class=\"primary\">连接 /bin/bash</button><button id=\"disconnect\" disabled>断开</button><span id=\"status\">未连接</span></div><small>此终端通过 PTY 启动设备上的 /bin/bash。仅允许一个并发会话；验证码错误会触发短时限制。请谨慎执行命令。</small></section>"
"<section class=\"card\"><pre id=\"output\">HyperFile Web Shell\n等待连接…\n</pre><div class=\"row\"><input id=\"command\" autocomplete=\"off\" autocapitalize=\"off\" spellcheck=\"false\" placeholder=\"输入命令，按 Enter 执行\" disabled><button id=\"interrupt\" disabled>Ctrl+C</button></div></section>"
"</main><script>(function(){var token=document.getElementById('token'),connect=document.getElementById('connect'),disconnect=document.getElementById('disconnect'),command=document.getElementById('command'),output=document.getElementById('output'),status=document.getElementById('status'),interrupt=document.getElementById('interrupt'),ws=null,ready=false;"
"function log(s){output.textContent+=s;output.scrollTop=output.scrollHeight}function state(s){status.textContent=s}function setConnected(v){connect.disabled=v;disconnect.disabled=!v;command.disabled=!v||!ready;interrupt.disabled=!v||!ready}"
"function clean(s){return s.replace(/\\x1b\\[[0-9;?]*[ -/]*[@-~]/g,'').replace(/\\x1b\\][^\\x07]*(?:\\x07|\\x1b\\\\)/g,'')}"
"connect.onclick=function(){if(ws)return;var code=token.value.trim();if(!code){state('请输入访问验证码');return}var proto=location.protocol==='https:'?'wss:':'ws:';ws=new WebSocket(proto+'//'+location.host+'/api/shell');ws.binaryType='arraybuffer';setConnected(true);ready=false;state('正在连接…');"
"ws.onopen=function(){ws.send(code);state('正在验证…')};ws.onmessage=function(ev){var text=typeof ev.data==='string'?ev.data:new TextDecoder().decode(ev.data);if(text==='HF_AUTH_OK'){ready=true;setConnected(true);state('已连接 /bin/bash');command.focus();return}if(text==='HF_AUTH_FAIL'){state('验证码错误或已触发限制');return}log(clean(text))};"
"ws.onerror=function(){state('连接失败：请检查设备是否存在可执行的 /bin/bash')};ws.onclose=function(){ws=null;ready=false;setConnected(false);state('已断开')}};"
"disconnect.onclick=function(){if(ws)ws.close()};function sendLine(){if(!ws||!ready)return;var v=command.value;command.value='';ws.send(v+'\\r')};command.addEventListener('keydown',function(e){if(e.key==='Enter'){e.preventDefault();sendLine()}});interrupt.onclick=function(){if(ws&&ready)ws.send('\\x03')};})();</script></body></html>";
    char head[160];
    int n=snprintf(head,sizeof(head),"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %lu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",(unsigned long)(sizeof(page)-1));
    if(n>0&&(size_t)n<sizeof(head)){(void)send_all(fd,head,(size_t)n);(void)send_all(fd,page,sizeof(page)-1);}
}

int hf_shell_upgrade(int fd, const char *headers)
{
    char key[160]="",upgrade[64]="",connection[128]="",version[16]="";
    if(!origin_matches_host(headers)){
        static const char denied[]="HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        (void)send_all(fd,denied,sizeof(denied)-1);return 0;
    }
    if(!get_header(headers,"Sec-WebSocket-Key",key,sizeof(key))||
       !get_header(headers,"Upgrade",upgrade,sizeof(upgrade))||
       !get_header(headers,"Connection",connection,sizeof(connection))||
       !get_header(headers,"Sec-WebSocket-Version",version,sizeof(version))||
       strcasecmp(upgrade,"websocket")!=0||!strcasestr(connection,"upgrade")||
       strcmp(version,"13")!=0){
        static const char bad[]="HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        (void)send_all(fd,bad,sizeof(bad)-1);return 0;
    }
    if(access(SHELL_PATH,X_OK)!=0){
        static const char missing[]="HTTP/1.1 503 Service Unavailable\r\nContent-Type: text/plain\r\nContent-Length: 24\r\nConnection: close\r\n\r\n/bin/bash is unavailable";
        (void)send_all(fd,missing,sizeof(missing)-1);return 0;
    }
    struct sockaddr_in peer;socklen_t peerlen=sizeof(peer);char ip[INET_ADDRSTRLEN]="unknown";
    if(getpeername(fd,(struct sockaddr *)&peer,&peerlen)==0&&peer.sin_family==AF_INET)
        (void)inet_ntop(AF_INET,&peer.sin_addr,ip,sizeof(ip));
    pthread_mutex_lock(&g_shell_lock);
    if(g_shell_sessions>=SHELL_SESSION_LIMIT){
        pthread_mutex_unlock(&g_shell_lock);
        static const char busy[]="HTTP/1.1 503 Service Unavailable\r\nContent-Length: 18\r\nConnection: close\r\n\r\nShell session busy";
        (void)send_all(fd,busy,sizeof(busy)-1);return 0;
    }
    g_shell_sessions++;
    pthread_mutex_unlock(&g_shell_lock);
    ShellArgs *args=(ShellArgs *)calloc(1,sizeof(*args));
    if(!args){pthread_mutex_lock(&g_shell_lock);g_shell_sessions--;pthread_mutex_unlock(&g_shell_lock);return 0;}
    args->fd=fd;snprintf(args->key,sizeof(args->key),"%s",key);snprintf(args->ip,sizeof(args->ip),"%s",ip);
    pthread_t thread;
    if(pthread_create(&thread,NULL,shell_worker,args)!=0){
        free(args);pthread_mutex_lock(&g_shell_lock);g_shell_sessions--;pthread_mutex_unlock(&g_shell_lock);
        static const char failed[]="HTTP/1.1 503 Service Unavailable\r\nContent-Length: 20\r\nConnection: close\r\n\r\nCannot start session";
        (void)send_all(fd,failed,sizeof(failed)-1);return 0;
    }
    pthread_detach(thread);return 1;
}
