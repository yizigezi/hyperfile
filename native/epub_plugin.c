/* HyperFile EPUB extension JSAPI. SPDX-License-Identifier: AGPL-3.0 */
#define _GNU_SOURCE
#include "quickjs.h"
#include "epub_parser.h"
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef JSModuleDef *(*LoadCModuleFunction)(JSContext *, const char *);
extern void registerCModuleLoader(const char *, LoadCModuleFunction);

typedef struct EpubParseTask {
    int id;
    int state; /* 0 running, 1 success, -1 failed */
    char *text, *title, *error, *path;
    struct EpubParseTask *next;
} EpubParseTask;
static pthread_mutex_t epub_tasks_mutex = PTHREAD_MUTEX_INITIALIZER;
static EpubParseTask *epub_tasks = NULL;
static int epub_next_task_id = 1;

static void *epub_parse_worker(void *arg)
{
    EpubParseTask *task = (EpubParseTask *)arg;
    char *title = NULL, *error = NULL;
    char *text = hf_epub_parse_file(task->path, &title, &error);
    free(task->path);
    task->path = NULL;
    pthread_mutex_lock(&epub_tasks_mutex);
    task->text = text;
    task->title = title;
    task->error = error;
    task->state = text ? 1 : -1;
    pthread_mutex_unlock(&epub_tasks_mutex);
    return NULL;
}

static JSValue js_start_epub_parse(JSContext *ctx, JSValueConst this_val,
                                   int argc, JSValueConst *argv)
{
    const char *path;
    EpubParseTask *task;
    pthread_t thread;
    (void)this_val;
    if (argc < 1) return JS_ThrowTypeError(ctx, "startEpubParse requires a file path");
    path = JS_ToCString(ctx, argv[0]);
    if (!path) return JS_EXCEPTION;
    task = (EpubParseTask *)calloc(1, sizeof(*task));
    if (!task) { JS_FreeCString(ctx, path); return JS_ThrowOutOfMemory(ctx); }
    task->path = strdup(path);
    JS_FreeCString(ctx, path);
    if (!task->path) { free(task); return JS_ThrowOutOfMemory(ctx); }
    pthread_mutex_lock(&epub_tasks_mutex);
    task->id = epub_next_task_id++;
    if (epub_next_task_id <= 0) epub_next_task_id = 1;
    task->next = epub_tasks;
    epub_tasks = task;
    pthread_mutex_unlock(&epub_tasks_mutex);
    if (pthread_create(&thread, NULL, epub_parse_worker, task) != 0) {
        pthread_mutex_lock(&epub_tasks_mutex);
        if (epub_tasks == task) epub_tasks = task->next;
        else { EpubParseTask *p = epub_tasks; while (p && p->next != task) p = p->next; if (p) p->next = task->next; }
        pthread_mutex_unlock(&epub_tasks_mutex);
        free(task->path); free(task); return JS_ThrowInternalError(ctx, "could not start EPUB worker");
    }
    pthread_detach(thread);
    return JS_NewInt32(ctx, task->id);
}

static JSValue js_poll_epub_parse(JSContext *ctx, JSValueConst this_val,
                                  int argc, JSValueConst *argv)
{
    int32_t id;
    EpubParseTask *task, *prev = NULL;
    JSValue result;
    (void)this_val;
    if (argc < 1 || JS_ToInt32(ctx, &id, argv[0]) != 0)
        return JS_ThrowTypeError(ctx, "pollEpubParse requires a task id");
    pthread_mutex_lock(&epub_tasks_mutex);
    for (task = epub_tasks; task && task->id != id; prev = task, task = task->next) {}
    if (!task) { pthread_mutex_unlock(&epub_tasks_mutex); return JS_ThrowReferenceError(ctx, "EPUB task not found"); }
    result = JS_NewObject(ctx);
    if (task->state == 0) {
        JS_SetPropertyStr(ctx, result, "done", JS_NewBool(ctx, 0));
        pthread_mutex_unlock(&epub_tasks_mutex);
        return result;
    }
    JS_SetPropertyStr(ctx, result, "done", JS_NewBool(ctx, 1));
    if (task->state > 0) {
        JS_SetPropertyStr(ctx, result, "text", JS_NewString(ctx, task->text ? task->text : ""));
        JS_SetPropertyStr(ctx, result, "title", JS_NewString(ctx, task->title ? task->title : ""));
    } else {
        JS_SetPropertyStr(ctx, result, "error", JS_NewString(ctx, task->error ? task->error : "EPUB parse failed"));
    }
    if (prev) prev->next = task->next; else epub_tasks = task->next;
    pthread_mutex_unlock(&epub_tasks_mutex);
    free(task->text); free(task->title); free(task->error); free(task);
    return result;
}


static int module_init(JSContext *ctx, JSModuleDef *m)
{
    JSValue api = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, api, "startEpubParse", JS_NewCFunction(ctx, js_start_epub_parse, "startEpubParse", 1));
    JS_SetPropertyStr(ctx, api, "pollEpubParse", JS_NewCFunction(ctx, js_poll_epub_parse, "pollEpubParse", 1));
    JS_SetModuleExport(ctx, m, "default", api);
    return 0;
}
static JSModuleDef *module_load(JSContext *ctx, const char *name)
{
    JSModuleDef *m = JS_NewCModule(ctx, name, module_init);
    if (m) JS_AddModuleExport(ctx, m, "default");
    return m;
}
__attribute__((visibility("default"))) void custom_init_jsapis(void)
{
    registerCModuleLoader("hyperfile_file_ext_epub", module_load);
}
