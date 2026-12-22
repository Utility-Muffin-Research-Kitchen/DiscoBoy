#include "disco_inhibit.h"
#include "cJSON.h"

#include <arpa/inet.h>      /* htonl / ntohl */
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

/* The daemon frames messages as a 4-byte big-endian length + JSON payload
   (Jawaka/internal/ipc/ipc.c), one request per connection. */

#define DISCO_INHIBIT_TIMEOUT_MS 250

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static char s_token[64];         /* the lease, or "" when we hold none */
static int  s_pending_fd = -1;   /* an acquire the daemon hasn't answered yet */
static bool s_refused = false;   /* it said no: don't ask again until the next play */

static bool disco__send_all(int fd, const void *buf, size_t n) {
    const char *p = (const char *)buf;
    while (n > 0) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);   /* a dying daemon must not SIGPIPE us */
        if (w <= 0) return false;
        p += w;
        n -= (size_t)w;
    }
    return true;
}

static bool disco__recv_all(int fd, void *buf, size_t n) {
    char *p = (char *)buf;
    while (n > 0) {
        ssize_t r = recv(fd, p, n, 0);
        if (r <= 0) return false;
        p += r;
        n -= (size_t)r;
    }
    return true;
}

static int disco__connect(void) {
    const char *path = getenv("UMRK_DAEMON_SOCKET");
    if (!path || !path[0]) path = getenv("JAWAKA_SOCKET_PATH");
    char fallback[256];
    if (!path || !path[0]) {
        const char *rt = getenv("JAWAKA_RUNTIME_DIR");
        if (!rt || !rt[0]) rt = getenv("UMRK_RUNTIME_PATH");
        if (!rt || !rt[0]) rt = "/tmp/jawaka-runtime";
        snprintf(fallback, sizeof(fallback), "%s/jawakad.sock", rt);
        path = fallback;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if ((size_t)snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path) >=
        sizeof(addr.sun_path)) return -1;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval tv = { .tv_sec = 0, .tv_usec = DISCO_INHIBIT_TIMEOUT_MS * 1000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) { close(fd); return -1; }
    return fd;
}

/* Send one request (consumed). Returns the socket its reply will come on, or -1. */
static int disco__request(cJSON *request) {
    char *body = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (!body) return -1;
    int fd = disco__connect();
    if (fd >= 0) {
        size_t body_len = strlen(body);
        uint32_t len = htonl((uint32_t)body_len);
        if (!disco__send_all(fd, &len, sizeof(len)) || !disco__send_all(fd, body, body_len)) {
            close(fd);
            fd = -1;
        }
    }
    free(body);
    return fd;
}

static bool disco__reply_ready(int fd) {
    struct pollfd p = { .fd = fd, .events = POLLIN };
    return poll(&p, 1, DISCO_INHIBIT_TIMEOUT_MS) > 0;
}

/* The parsed reply (caller frees), or NULL. */
static cJSON *disco__read_reply(int fd) {
    uint32_t len = 0;
    if (!disco__recv_all(fd, &len, sizeof(len))) return NULL;
    len = ntohl(len);
    if (len == 0 || len > 65536) return NULL;
    char *buf = (char *)malloc(len + 1);
    if (!buf) return NULL;
    cJSON *reply = NULL;
    if (disco__recv_all(fd, buf, len)) {
        buf[len] = '\0';
        reply = cJSON_Parse(buf);
    }
    free(buf);
    return reply;
}

/* Collect the answer to the acquire. The daemon grants the lease even when it
   gets to our request late, and only the token releases it, so a slow reply
   keeps its socket and is looked for again on the next update. */
static void disco__finish_acquire(void) {
    if (!disco__reply_ready(s_pending_fd)) return;
    cJSON *reply = disco__read_reply(s_pending_fd);
    close(s_pending_fd);
    s_pending_fd = -1;
    if (!reply) return;
    cJSON *token = cJSON_GetObjectItemCaseSensitive(reply, "token");
    if (cJSON_IsString(token) && token->valuestring)
        snprintf(s_token, sizeof(s_token), "%s", token->valuestring);
    else
        s_refused = true;
    cJSON_Delete(reply);
}

static void disco__acquire(void) {
    cJSON *request = cJSON_CreateObject();
    if (!request) return;
    cJSON_AddStringToObject(request, "type", "suspend-inhibit-acquire");
    cJSON_AddStringToObject(request, "scope", "block-suspend");
    cJSON_AddStringToObject(request, "reason", "Disco Boy: music");   /* 63 bytes at most */
    s_pending_fd = disco__request(request);
    if (s_pending_fd >= 0) disco__finish_acquire();
}

static void disco__release(void) {
    cJSON *request = cJSON_CreateObject();
    if (!request) return;
    cJSON_AddStringToObject(request, "type", "suspend-inhibit-release");
    cJSON_AddStringToObject(request, "token", s_token);
    int fd = disco__request(request);
    if (fd < 0) return;              /* not delivered: try again on the next update */
    s_token[0] = '\0';
    if (disco__reply_ready(fd)) cJSON_Delete(disco__read_reply(fd));
    close(fd);
}

bool disco_inhibit_held(void) { return s_token[0] != '\0'; }

void disco_inhibit_update(bool playing) {
    if (s_pending_fd >= 0) disco__finish_acquire();
    if (!playing) {
        s_refused = false;
        if (s_token[0]) disco__release();
    } else if (!s_token[0] && s_pending_fd < 0 && !s_refused) {
        disco__acquire();
    }
}
