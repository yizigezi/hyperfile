#define _GNU_SOURCE
#include "app_manager.h"
#include "file_manager.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void test_app_id_guard(void)
{
    assert(hf_app_id_valid("8026111800000002"));
    assert(hf_app_id_valid("reader-app.v2"));
    assert(!hf_app_id_valid(""));
    assert(!hf_app_id_valid("../etc"));
    assert(!hf_app_id_valid("app;reboot"));
    assert(!hf_app_id_valid("app id"));
    assert(!hf_app_id_valid(".."));
}

static void test_uninstall_manifest_guard(void)
{
    static const char allowed[] = "{\"props\":{\"supportUnInstall\":true}}";
    static const char denied[] = "{\"props\":{\"supportUnInstall\":false}}";
    static const char missing[] = "{\"props\":{}}";
    static const char wrong_type[] = "{\"props\":{\"supportUnInstall\":\"true\"}}";
    assert(hf_app_manifest_supports_uninstall(allowed, sizeof(allowed) - 1));
    assert(!hf_app_manifest_supports_uninstall(denied, sizeof(denied) - 1));
    assert(!hf_app_manifest_supports_uninstall(missing, sizeof(missing) - 1));
    assert(!hf_app_manifest_supports_uninstall(wrong_type, sizeof(wrong_type) - 1));
    assert(!hf_app_manifest_supports_uninstall("{", 1));
}

static void test_registry_parser(void)
{
    static const char registry[] =
        "{\"packages\":[{\"appid\":\"app-1\",\"name\":\"中文 \\\"Reader\\\"\","
        "\"version\":\"1.2\",\"installPath\":\"/elsewhere/\"},"
        "{\"appid\":\"../escape\",\"name\":\"unsafe\"}]}";
    static const char malformed[] = "{\"packages\":[{\"appid\":\"x\",}]}";
    char json[2048];
    assert(hf_app_registry_parse(registry, sizeof(registry) - 1,
                                 json, sizeof(json)) == 0);
    assert(strstr(json, "\"appid\":\"app-1\"") != NULL);
    assert(strstr(json, "中文 \\\"Reader\\\"") != NULL);
    assert(strstr(json, "\"uninstallAllowed\":false") != NULL);
    assert(strstr(json, "../escape") == NULL);
    assert(hf_app_registry_parse(malformed, sizeof(malformed) - 1,
                                 json, sizeof(json)) != 0);
    assert(hf_app_registry_parse(registry, sizeof(registry) - 1,
                                 json, 8) != 0);
}

static void test_safe_file_open(void)
{
    char root[] = "/tmp/hyperfile-app-test-XXXXXX";
    char file[256], linkpath[256], outside[256];
    struct stat info;
    int fd;
    assert(mkdtemp(root) != NULL);
    snprintf(file, sizeof(file), "%s/file.txt", root);
    snprintf(linkpath, sizeof(linkpath), "%s/link.txt", root);
    snprintf(outside, sizeof(outside), "%s.outside", root);
    fd = open(file, O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(fd >= 0);
    assert(write(fd, "ok", 2) == 2);
    close(fd);
    fd = open(outside, O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(fd >= 0);
    close(fd);
    assert(symlink(outside, linkpath) == 0);
    fd = hf_fm_open_regular(root, "file.txt", &info);
    assert(fd >= 0 && info.st_size == 2);
    close(fd);
    errno = 0;
    assert(hf_fm_open_regular(root, "../outside", &info) < 0);
    assert(errno == EINVAL);
    assert(hf_fm_open_regular(root, "link.txt", &info) < 0);
    unlink(linkpath);
    unlink(file);
    unlink(outside);
    rmdir(root);
}

int main(void)
{
    test_app_id_guard();
    test_uninstall_manifest_guard();
    test_registry_parser();
    test_safe_file_open();
    puts("app manager and secure file path tests passed");
    return 0;
}
