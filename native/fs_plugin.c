/* SPDX-License-Identifier: AGPL-3.0-only
 * Derived from yizigezi/readex native/fs_plugin.c; file operations adapted from HyperApps native/local_ops_plugin.c.
 */
#include "quickjs.h"
#include <limits.h>
#include <stdint.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef JSModuleDef* (*LoadCModuleFunction)(JSContext* context, const char* moduleName);
extern void registerCModuleLoader(const char* moduleName, LoadCModuleFunction loader);



static JSValue make_resolved_promise(JSContext* ctx, JSValue value)
{
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    JS_Call(ctx, funcs[0], JS_UNDEFINED, 1, (JSValueConst*)&value);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    JS_FreeValue(ctx, value);
    return promise;
}

static JSValue make_rejected_promise(JSContext* ctx, JSValue error)
{
    JSValue funcs[2];
    JSValue promise = JS_NewPromiseCapability(ctx, funcs);
    JS_Call(ctx, funcs[1], JS_UNDEFINED, 1, (JSValueConst*)&error);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    JS_FreeValue(ctx, error);
    return promise;
}

static JSValue make_error(JSContext* ctx, const char* syscall, const char* path)
{
    char msg[512];
    snprintf(msg, sizeof(msg), "%s %s: %s",
             syscall, path ? path : "", strerror(errno));
    JSValue error = JS_NewError(ctx);
    JS_SetPropertyStr(ctx, error, "message", JS_NewString(ctx, msg));
    return error;
}

static JSValue make_error_code(JSContext* ctx, const char* syscall, const char* path, int code)
{
    char msg[512];
    snprintf(msg, sizeof(msg), "%s %s: %s", syscall, path ? path : "", strerror(code));
    JSValue error = JS_NewError(ctx);
    JS_SetPropertyStr(ctx, error, "message", JS_NewString(ctx, msg));
    return error;
}

static JSValue reject_errno(JSContext* ctx, const char* syscall, const char* path)
{
    return make_rejected_promise(ctx, make_error(ctx, syscall, path));
}

static JSValue resolve_bool(JSContext* ctx, int value)
{
    return make_resolved_promise(ctx, JS_NewBool(ctx, value != 0));
}




static char* path_join(const char* dir, const char* name)
{
    size_t dl = strlen(dir);
    size_t nl = strlen(name);
    int need_sep = (dl > 0 && dir[dl - 1] != '/');
    char* buf = (char*)malloc(dl + need_sep + nl + 1);
    if (!buf)
        return NULL;
    memcpy(buf, dir, dl);
    if (need_sep)
        buf[dl] = '/';
    memcpy(buf + dl + need_sep, name, nl + 1);
    return buf;
}


static int mkdir_p(const char* path)
{
    size_t len = strlen(path);
    char* buf = (char*)malloc(len + 1);
    if (!buf)
        return -1;
    memcpy(buf, path, len + 1);

    char* p = buf;
    if (*p == '/')
        p++;
    for (; *p; p++) {
        if (*p != '/')
            continue;
        *p = '\0';
        if (mkdir(buf, 0755) != 0 && errno != EEXIST) {
            free(buf);
            return -1;
        }
        *p = '/';
    }
    if (mkdir(buf, 0755) != 0 && errno != EEXIST) {
        free(buf);
        return -1;
    }
    free(buf);
    return 0;
}


static int rm_rf(const char* path)
{
    struct stat st;
    if (lstat(path, &st) != 0)
        return -1;

    if (!S_ISDIR(st.st_mode))
        return unlink(path);

    DIR* dir = opendir(path);
    if (!dir)
        return -1;

    struct dirent* ent;
    int ret = 0;
    while ((ent = readdir(dir))) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;
        char* child = path_join(path, ent->d_name);
        if (!child) {
            ret = -1;
            break;
        }
        ret = rm_rf(child);
        free(child);
        if (ret != 0)
            break;
    }
    closedir(dir);
    if (ret != 0)
        return -1;
    return rmdir(path);
}



static JSValue dirent_is_file(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;
    JSValue flag = JS_GetPropertyStr(ctx, this_val, "__isFile");
    JSValue ret = JS_NewBool(ctx, JS_ToBool(ctx, flag));
    JS_FreeValue(ctx, flag);
    return ret;
}

static JSValue dirent_is_directory(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)argc;
    (void)argv;
    JSValue flag = JS_GetPropertyStr(ctx, this_val, "__isDirectory");
    JSValue ret = JS_NewBool(ctx, JS_ToBool(ctx, flag));
    JS_FreeValue(ctx, flag);
    return ret;
}



static JSValue fs_readdir(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;

    int with_types = 0;
    if (argc > 1 && JS_IsObject(argv[1])) {
        JSValue flag = JS_GetPropertyStr(ctx, argv[1], "withFileTypes");
        with_types = JS_ToBool(ctx, flag);
        JS_FreeValue(ctx, flag);
    }

    DIR* dir = opendir(path);
    if (!dir) {
        JSValue err = make_error(ctx, "readdir", path);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, err);
    }

    JSValue arr = JS_NewArray(ctx);
    struct dirent* ent;
    uint32_t idx = 0;

    while ((ent = readdir(dir))) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        if (!with_types) {
            JS_SetPropertyUint32(ctx, arr, idx++, JS_NewString(ctx, ent->d_name));
            continue;
        }

        char* full = path_join(path, ent->d_name);
        struct stat st;
        int is_file = 0, is_dir = 0;
        if (full && lstat(full, &st) == 0) {
            is_file = S_ISREG(st.st_mode);
            is_dir = S_ISDIR(st.st_mode);
        }

        JSValue obj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, obj, "name", JS_NewString(ctx, ent->d_name));
        JS_SetPropertyStr(ctx, obj, "path",
                          JS_NewString(ctx, full ? full : ent->d_name));
        JS_SetPropertyStr(ctx, obj, "__isFile", JS_NewBool(ctx, is_file));
        JS_SetPropertyStr(ctx, obj, "__isDirectory", JS_NewBool(ctx, is_dir));
        JS_SetPropertyStr(ctx, obj, "isFile",
                          JS_NewCFunction(ctx, dirent_is_file, "isFile", 0));
        JS_SetPropertyStr(ctx, obj, "isDirectory",
                          JS_NewCFunction(ctx, dirent_is_directory, "isDirectory", 0));
        JS_SetPropertyUint32(ctx, arr, idx++, obj);
        free(full);
    }

    closedir(dir);
    JS_FreeCString(ctx, path);
    return make_resolved_promise(ctx, arr);
}

static JSValue fs_stat(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;

    struct stat st;
    if (stat(path, &st) != 0) {
        JSValue err = make_error(ctx, "stat", path);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, err);
    }
    JS_FreeCString(ctx, path);

    JSValue obj = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, obj, "size", JS_NewInt64(ctx, st.st_size));
    JS_SetPropertyStr(ctx, obj, "mode", JS_NewInt32(ctx, st.st_mode));
    JS_SetPropertyStr(ctx, obj, "mtimeMs",
                      JS_NewFloat64(ctx, (double)st.st_mtime * 1000.0));
    JS_SetPropertyStr(ctx, obj, "isFile", JS_NewBool(ctx, S_ISREG(st.st_mode)));
    JS_SetPropertyStr(ctx, obj, "isDirectory", JS_NewBool(ctx, S_ISDIR(st.st_mode)));
    return make_resolved_promise(ctx, obj);
}

static JSValue fs_exists(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;
    int ok = access(path, F_OK) == 0;
    JS_FreeCString(ctx, path);
    return resolve_bool(ctx, ok);
}

static JSValue fs_mkdir(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;
    int ok = mkdir_p(path) == 0;
    JS_FreeCString(ctx, path);
    return resolve_bool(ctx, ok);
}

static JSValue fs_rm(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;
    int ok = rm_rf(path) == 0;
    JS_FreeCString(ctx, path);
    return resolve_bool(ctx, ok);
}

static JSValue fs_unlink(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;
    int ok = unlink(path) == 0;
    JS_FreeCString(ctx, path);
    return resolve_bool(ctx, ok);
}

static JSValue fs_read_file(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;

    FILE* fp = fopen(path, "rb");
    if (!fp) {
        JSValue err = make_error(ctx, "readFile", path);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, err);
    }

    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    rewind(fp);
    if (size < 0)
        size = 0;

    char* buf = (char*)malloc((size_t)size + 1);
    if (!buf) {
        fclose(fp);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, JS_NewError(ctx));
    }
    size_t nread = fread(buf, 1, (size_t)size, fp);
    fclose(fp);

    JSValue result = JS_NewStringLen(ctx, buf, (size_t)nread);
    free(buf);
    JS_FreeCString(ctx, path);
    return make_resolved_promise(ctx, result);
}

static JSValue fs_write_file(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path)
        return JS_EXCEPTION;

    size_t len;
    const char* data = JS_ToCStringLen(ctx, &len, argv[1]);
    if (!data) {
        JS_FreeCString(ctx, path);
        return JS_EXCEPTION;
    }

    FILE* fp = fopen(path, "wb");
    if (!fp) {
        JSValue err = make_error(ctx, "writeFile", path);
        JS_FreeCString(ctx, path);
        JS_FreeCString(ctx, data);
        return make_rejected_promise(ctx, err);
    }
    fwrite(data, 1, len, fp);
    fclose(fp);

    JS_FreeCString(ctx, path);
    JS_FreeCString(ctx, data);
    return make_resolved_promise(ctx, JS_UNDEFINED);
}



static int copy_path_recursive(const char *source, const char *destination)
{
    struct stat st;
    if (lstat(source, &st) != 0) return -1;
    if (S_ISLNK(st.st_mode)) { errno = ELOOP; return -1; }
    if (S_ISDIR(st.st_mode)) {
        DIR *dir;
        struct dirent *entry;
        if (mkdir(destination, st.st_mode & 0777) != 0 && errno != EEXIST) return -1;
        dir = opendir(source);
        if (!dir) return -1;
        while ((entry = readdir(dir)) != NULL) {
            char src[PATH_MAX], dst[PATH_MAX];
            int x, y;
            if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
            x = snprintf(src, sizeof(src), "%s/%s", source, entry->d_name);
            y = snprintf(dst, sizeof(dst), "%s/%s", destination, entry->d_name);
            if (x < 0 || y < 0 || (size_t)x >= sizeof(src) || (size_t)y >= sizeof(dst)) {
                closedir(dir); errno = ENAMETOOLONG; return -1;
            }
            if (copy_path_recursive(src, dst) != 0) {
                int saved = errno; closedir(dir); errno = saved; return -1;
            }
        }
        closedir(dir);
        return chmod(destination, st.st_mode & 0777);
    }
    if (!S_ISREG(st.st_mode)) { errno = EINVAL; return -1; }
    {
        int in = open(source, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        int out, saved = 0;
        char buffer[32768];
        if (in < 0) return -1;
        out = open(destination, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                   st.st_mode & 0777);
        if (out < 0) { saved = errno; close(in); errno = saved; return -1; }
        for (;;) {
            ssize_t nr = read(in, buffer, sizeof(buffer));
            if (nr < 0 && errno == EINTR) continue;
            if (nr < 0) { saved = errno; break; }
            if (nr == 0) break;
            {
                ssize_t off = 0;
                while (off < nr) {
                    ssize_t nw = write(out, buffer + off, (size_t)(nr - off));
                    if (nw < 0 && errno == EINTR) continue;
                    if (nw <= 0) { saved = nw == 0 ? EIO : errno; break; }
                    off += nw;
                }
            }
            if (saved) break;
        }
        if (!saved && fchmod(out, st.st_mode & 0777) != 0) saved = errno;
        if (close(in) != 0 && !saved) saved = errno;
        if (close(out) != 0 && !saved) saved = errno;
        if (saved) { unlink(destination); errno = saved; return -1; }
    }
    return 0;
}

static JSValue js_copy_path(JSContext *ctx, JSValueConst this_val,
                            int argc, JSValueConst *argv)
{
    const char *source, *destination;
    int result, saved;
    (void)this_val;
    if (argc < 2) return JS_ThrowTypeError(ctx, "copyPath requires source and destination");
    source = JS_ToCString(ctx, argv[0]);
    if (!source) return JS_EXCEPTION;
    destination = JS_ToCString(ctx, argv[1]);
    if (!destination) { JS_FreeCString(ctx, source); return JS_EXCEPTION; }
    result = copy_path_recursive(source, destination);
    saved = errno;
    JS_FreeCString(ctx, source);
    JS_FreeCString(ctx, destination);
    if (result != 0) return make_rejected_promise(ctx, make_error_code(ctx, "copyPath", NULL, saved));
    return make_resolved_promise(ctx, JS_UNDEFINED);
}


static JSValue js_rename_path(JSContext *ctx, JSValueConst this_val,
                              int argc, JSValueConst *argv)
{
    const char *source, *destination;
    int result, saved;
    (void)this_val;
    if (argc < 2) return JS_ThrowTypeError(ctx, "renamePath requires source and destination");
    source = JS_ToCString(ctx, argv[0]);
    if (!source) return JS_EXCEPTION;
    destination = JS_ToCString(ctx, argv[1]);
    if (!destination) { JS_FreeCString(ctx, source); return JS_EXCEPTION; }
    result = rename(source, destination);
    saved = errno;
    JS_FreeCString(ctx, source);
    JS_FreeCString(ctx, destination);
    if (result != 0) return make_rejected_promise(ctx, make_error_code(ctx, "renamePath", NULL, saved));
    return make_resolved_promise(ctx, JS_UNDEFINED);
}


static JSValue fs_read_binary(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    (void)argc;
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path) return JS_EXCEPTION;
    FILE* fp = fopen(path, "rb");
    if (!fp) {
        JSValue error = make_error(ctx, "readBinary", path);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, error);
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        JSValue error = make_error(ctx, "readBinary", path);
        fclose(fp);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, error);
    }
    long size = ftell(fp);
    if (size < 0 || (unsigned long)size > 64UL * 1024UL * 1024UL || fseek(fp, 0, SEEK_SET) != 0) {
        JS_FreeCString(ctx, path);
        fclose(fp);
        return make_rejected_promise(ctx, JS_NewError(ctx));
    }
    uint8_t* buffer = (uint8_t*)malloc(size ? (size_t)size : 1);
    if (!buffer) {
        JS_FreeCString(ctx, path);
        fclose(fp);
        return JS_ThrowOutOfMemory(ctx);
    }
    size_t count = fread(buffer, 1, (size_t)size, fp);
    int failed = ferror(fp);
    int saved = errno ? errno : EIO;
    fclose(fp);
    JS_FreeCString(ctx, path);
    if (failed || count != (size_t)size) {
        free(buffer);
        return make_rejected_promise(ctx, make_error_code(ctx, "readBinary", NULL, saved));
    }
    JSValue result = JS_NewArrayBufferCopy(ctx, buffer, count);
    free(buffer);
    return make_resolved_promise(ctx, result);
}

static JSValue fs_read_range(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv)
{
    (void)this_val;
    if (argc < 3) return JS_ThrowTypeError(ctx, "readRange requires path, offset and length");
    const char* path = JS_ToCString(ctx, argv[0]);
    if (!path) return JS_EXCEPTION;
    int64_t offset;
    int32_t requested;
    if (JS_ToInt64(ctx, &offset, argv[1]) != 0 || JS_ToInt32(ctx, &requested, argv[2]) != 0) {
        JS_FreeCString(ctx, path);
        return JS_EXCEPTION;
    }
    if (offset < 0 || requested < 0 || requested > 256 * 1024) {
        JS_FreeCString(ctx, path);
        return JS_ThrowRangeError(ctx, "readRange range is invalid or exceeds 256 KiB");
    }
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        int saved = errno;
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, make_error_code(ctx, "readRange", NULL, saved));
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        int saved = errno ? errno : EINVAL;
        close(fd);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, make_error_code(ctx, "readRange", NULL, saved));
    }
    if ((uint64_t)offset > (uint64_t)st.st_size) {
        close(fd);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, make_error_code(ctx, "readRange", NULL, EINVAL));
    }
    size_t length = (size_t)requested;
    if ((uint64_t)length > (uint64_t)st.st_size - (uint64_t)offset)
        length = (size_t)((uint64_t)st.st_size - (uint64_t)offset);
    if (lseek(fd, (off_t)offset, SEEK_SET) < 0) {
        int saved = errno;
        close(fd);
        JS_FreeCString(ctx, path);
        return make_rejected_promise(ctx, make_error_code(ctx, "readRange", NULL, saved));
    }
    uint8_t* buffer = (uint8_t*)malloc(length ? length : 1);
    if (!buffer) {
        close(fd);
        JS_FreeCString(ctx, path);
        return JS_ThrowOutOfMemory(ctx);
    }
    size_t total = 0;
    while (total < length) {
        ssize_t amount = read(fd, buffer + total, length - total);
        if (amount < 0 && errno == EINTR) continue;
        if (amount < 0) {
            int saved = errno;
            free(buffer);
            close(fd);
            JS_FreeCString(ctx, path);
            return make_rejected_promise(ctx, make_error_code(ctx, "readRange", NULL, saved));
        }
        if (amount == 0) break;
        total += (size_t)amount;
    }
    close(fd);
    JS_FreeCString(ctx, path);
    JSValue result = JS_NewArrayBufferCopy(ctx, buffer, total);
    free(buffer);
    return make_resolved_promise(ctx, result);
}

static int fs_module_init(JSContext* ctx, JSModuleDef* m)
{
    JSValue fs = JS_NewObject(ctx);

    JS_SetPropertyStr(ctx, fs, "readdir", JS_NewCFunction(ctx, fs_readdir, "readdir", 1));
    JS_SetPropertyStr(ctx, fs, "stat", JS_NewCFunction(ctx, fs_stat, "stat", 1));
    JS_SetPropertyStr(ctx, fs, "fileInfo", JS_NewCFunction(ctx, fs_stat, "fileInfo", 1));
    JS_SetPropertyStr(ctx, fs, "readRange", JS_NewCFunction(ctx, fs_read_range, "readRange", 3));
    JS_SetPropertyStr(ctx, fs, "exists", JS_NewCFunction(ctx, fs_exists, "exists", 1));
    JS_SetPropertyStr(ctx, fs, "mkdir", JS_NewCFunction(ctx, fs_mkdir, "mkdir", 1));
    JS_SetPropertyStr(ctx, fs, "rm", JS_NewCFunction(ctx, fs_rm, "rm", 1));
    JS_SetPropertyStr(ctx, fs, "unlink", JS_NewCFunction(ctx, fs_unlink, "unlink", 1));
    JS_SetPropertyStr(ctx, fs, "readFile", JS_NewCFunction(ctx, fs_read_file, "readFile", 1));
    JS_SetPropertyStr(ctx, fs, "readBinary", JS_NewCFunction(ctx, fs_read_binary, "readBinary", 1));
    JS_SetPropertyStr(ctx, fs, "writeFile", JS_NewCFunction(ctx, fs_write_file, "writeFile", 2));
    JS_SetPropertyStr(ctx, fs, "copyPath", JS_NewCFunction(ctx, js_copy_path, "copyPath", 2));
    JS_SetPropertyStr(ctx, fs, "renamePath", JS_NewCFunction(ctx, js_rename_path, "renamePath", 2));

    JS_SetModuleExport(ctx, m, "default", fs);
    return 0;
}

static JSModuleDef* fs_module_load(JSContext* ctx, const char* module_name)
{
    JSModuleDef* m = JS_NewCModule(ctx, module_name, fs_module_init);
    if (!m)
        return NULL;
    JS_AddModuleExport(ctx, m, "default");
    return m;
}


__attribute__((visibility("default")))
void custom_init_jsapis(void)
{
    registerCModuleLoader("fs", fs_module_load);
}
