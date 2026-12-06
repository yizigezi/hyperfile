#ifndef HYPERFILE_APP_MANAGER_H
#define HYPERFILE_APP_MANAGER_H

#include <stddef.h>

enum {
    HF_APP_START = 1,
    HF_APP_UNINSTALL = 2
};

int hf_app_id_valid(const char *appid);
int hf_app_manifest_supports_uninstall(const char *manifest, size_t length);
int hf_app_registry_parse(const char *registry, size_t length, char *json, size_t capacity);
int hf_apps_list_json(char *json, size_t capacity);
int hf_app_installed(const char *appid);
int hf_app_uninstall_allowed(const char *appid);
int hf_app_exec(int action, const char *appid);
int hf_app_spawn(int action, const char *appid);

#endif
