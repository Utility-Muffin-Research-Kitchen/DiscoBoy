#include "disco_inhibit.h"
#include "cJSON.h"

#include <arpa/inet.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)

/* A stand-in for jawakad: one request per connection, answered in turn. */
static const char TOKEN[] = "0123456789abcdef0123456789abcdef";
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int  acquires, releases, leases;
static bool refuse;
static int  delay_ms;

static void read_all(int fd, void *buf, size_t n) {
    for (size_t off = 0; off < n;) {
        ssize_t r = read(fd, (char *)buf + off, n - off);
        CHECK(r > 0);
        off += (size_t)r;
    }
}

static const char *text(cJSON *o, const char *key) {
    const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, key));
    return s ? s : "";
}

static void *serve(void *arg) {
    int server = *(int *)arg;
    for (;;) {
        int fd = accept(server, NULL, NULL);
        if (fd < 0) return NULL;
        uint32_t len = 0;
        read_all(fd, &len, sizeof(len));
        len = ntohl(len);
        char body[512];
        CHECK(len < sizeof(body));
        read_all(fd, body, len);
        body[len] = '\0';
        cJSON *req = cJSON_Parse(body);
        CHECK(req);

        char reply[256];
        pthread_mutex_lock(&lock);
        int wait_ms = delay_ms;
        if (strcmp(text(req, "type"), "suspend-inhibit-acquire") == 0) {
            CHECK(strcmp(text(req, "scope"), "block-suspend") == 0);
            size_t reason = strlen(text(req, "reason"));
            CHECK(reason > 0 && reason < 64);        /* the daemon refuses a longer one */
            acquires++;
            if (refuse) snprintf(reply, sizeof(reply), "{\"type\":\"error\"}");
            else {
                leases++;
                snprintf(reply, sizeof(reply),
                         "{\"type\":\"suspend-inhibit-acquired\",\"token\":\"%s\"}", TOKEN);
            }
        } else {
            CHECK(strcmp(text(req, "type"), "suspend-inhibit-release") == 0);
            CHECK(strcmp(text(req, "token"), TOKEN) == 0);
            releases++;
            leases--;
            snprintf(reply, sizeof(reply), "{\"type\":\"ok\"}");
        }
        pthread_mutex_unlock(&lock);
        cJSON_Delete(req);

        usleep((useconds_t)wait_ms * 1000);
        uint32_t rlen = htonl((uint32_t)strlen(reply));
        CHECK(write(fd, &rlen, sizeof(rlen)) == (ssize_t)sizeof(rlen));
        CHECK(write(fd, reply, strlen(reply)) == (ssize_t)strlen(reply));
        close(fd);
    }
}

static void expect(int want_acquires, int want_releases, int want_leases, bool held) {
    pthread_mutex_lock(&lock);
    if (acquires != want_acquires || releases != want_releases || leases != want_leases ||
        disco_inhibit_held() != held) {
        fprintf(stderr, "acquires %d (want %d), releases %d (%d), leases %d (%d), held %d (%d)\n",
                acquires, want_acquires, releases, want_releases, leases, want_leases,
                disco_inhibit_held(), held);
        exit(1);
    }
    acquires = releases = 0;
    pthread_mutex_unlock(&lock);
}

static void mode(bool no, int ms) {
    pthread_mutex_lock(&lock);
    refuse = no;
    delay_ms = ms;
    pthread_mutex_unlock(&lock);
}

int main(void) {
    char dir[] = "/tmp/disco-inhibit-XXXXXX";
    CHECK(mkdtemp(dir));
    unsetenv("UMRK_DAEMON_SOCKET");
    unsetenv("JAWAKA_SOCKET_PATH");
    setenv("JAWAKA_RUNTIME_DIR", dir, 1);

    /* no daemon: silent */
    disco_inhibit_update(true);
    disco_inhibit_update(false);
    expect(0, 0, 0, false);

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s/jawakad.sock", dir);
    int server = socket(AF_UNIX, SOCK_STREAM, 0);
    CHECK(server >= 0);
    CHECK(bind(server, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    CHECK(listen(server, 8) == 0);
    pthread_t thread;
    CHECK(pthread_create(&thread, NULL, serve, &server) == 0);

    /* nothing plays: no calls */
    disco_inhibit_update(false);
    expect(0, 0, 0, false);

    /* one lease for as long as it plays, gone on pause, back on resume */
    for (int i = 0; i < 3; i++) disco_inhibit_update(true);
    expect(1, 0, 1, true);
    for (int i = 0; i < 3; i++) disco_inhibit_update(false);
    expect(0, 1, 0, false);
    disco_inhibit_update(true);
    disco_inhibit_update(false);
    expect(1, 1, 0, false);

    /* refused: asked once per play, not on every update */
    mode(true, 0);
    for (int i = 0; i < 3; i++) disco_inhibit_update(true);
    expect(1, 0, 0, false);
    mode(false, 0);
    disco_inhibit_update(false);
    disco_inhibit_update(true);
    expect(1, 0, 1, true);
    disco_inhibit_update(false);
    expect(0, 1, 0, false);

    /* a slow answer: no second lease, and the token still arrives */
    mode(false, 400);
    disco_inhibit_update(true);
    expect(1, 0, 1, false);
    mode(false, 0);
    disco_inhibit_update(true);
    expect(0, 0, 1, true);
    disco_inhibit_update(false);
    expect(0, 1, 0, false);

    /* paused before the slow answer came: the lease is still given back */
    mode(false, 400);
    disco_inhibit_update(true);
    mode(false, 0);
    disco_inhibit_update(false);
    expect(1, 1, 0, false);

    /* the daemon goes away while we hold the lease: silent */
    disco_inhibit_update(true);
    expect(1, 0, 1, true);
    unlink(addr.sun_path);
    disco_inhibit_update(false);
    disco_inhibit_update(true);

    rmdir(dir);
    puts("disco_inhibit_test: ok");
    return 0;
}
