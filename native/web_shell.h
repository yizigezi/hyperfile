#ifndef HYPERFILE_WEB_SHELL_H
#define HYPERFILE_WEB_SHELL_H

/* Serves the built-in terminal page. */
void hf_shell_serve_page(int fd);

/*
 * Validates the WebSocket request and transfers fd ownership to a detached
 * session thread on success. Returns 1 when ownership was transferred.
 */
int hf_shell_upgrade(int fd, const char *headers);

#endif
