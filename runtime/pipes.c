// Named pipes (\\.\pipe\name) over Unix domain sockets, so they work between threads and between programs built
// with wintomac. The server's handle keeps one file descriptor number for its whole life: ConnectNamedPipe
// accepts a client and puts it there with dup2, so ReadFile, WriteFile and PeekNamedPipe need nothing special.
// Byte mode only: message boundaries of PIPE_TYPE_MESSAGE pipes are not kept.
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "win32.h"

#define INVALID ((u64)-1)
#define MAX_PIPES 64
typedef struct { int fd, listener; char path[104]; } Instance;   // listener is shared by instances of one name
static Instance inst[MAX_PIPES];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// "\\.\pipe\Name" -> /tmp/wintomac-<uid>/<hash of the lowercased name>; 0 if `name` is not a pipe name.
static int socket_path(const char *name, char *out, size_t max) {
    if (strncasecmp(name, "\\\\.\\pipe\\", 9)) return 0;
    char dir[64]; struct stat st;
    snprintf(dir, sizeof dir, "/tmp/wintomac-%u", (unsigned)getuid());
    mkdir(dir, 0700);
    if (lstat(dir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077)) return 0;  // not ours
    u64 h = 1469598103934665603ull;
    for (const char *p = name + 9; *p; p++) { h ^= (u8)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p); h *= 1099511628211ull; }
    snprintf(out, max, "%s/%016llx", dir, (unsigned long long)h);
    return 1;
}
static struct sockaddr_un address(const char *path) {
    struct sockaddr_un a = { 0 };
    a.sun_family = AF_UNIX; snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    return a;
}

// Client side of CreateFile. Returns 0 if `name` is not a pipe name.
u64 rt_pipe_open(const char *name) {
    char path[104];
    if (!socket_path(name, path, sizeof path)) return 0;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un a = address(path);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a)) {
        if (fd >= 0) close(fd);
        rt_set_last_error(2); return INVALID;              // ERROR_FILE_NOT_FOUND: no server
    }
    u64 h = rt_handle_new(H_FILE, fd);
    rt_handle_own_fd(h);
    return h;
}

static u64 create(const char *name) {
    char path[104];
    if (!socket_path(name, path, sizeof path)) { rt_set_last_error(123); return INVALID; }   // ERROR_INVALID_NAME
    pthread_mutex_lock(&lock);
    int listener = -1, slot = -1;
    for (int i = 0; i < MAX_PIPES; i++) {
        if (inst[i].path[0] && !strcmp(inst[i].path, path)) listener = inst[i].listener;
        if (!inst[i].path[0] && slot < 0) slot = i;
    }
    if (listener < 0 && slot >= 0) {
        struct sockaddr_un a = address(path);
        unlink(path);
        listener = socket(AF_UNIX, SOCK_STREAM, 0);
        if (listener >= 0 && (bind(listener, (struct sockaddr *)&a, sizeof a) || listen(listener, 16))) { close(listener); listener = -1; }
    }
    int fd = listener >= 0 && slot >= 0 ? dup(listener) : -1;
    if (fd >= 0) { inst[slot].fd = fd; inst[slot].listener = listener; snprintf(inst[slot].path, sizeof inst[slot].path, "%s", path); }
    pthread_mutex_unlock(&lock);
    if (fd < 0) { rt_set_last_error(231); return INVALID; }    // ERROR_PIPE_BUSY
    u64 h = rt_handle_new(H_FILE, fd);
    rt_handle_own_fd(h);
    return h;
}

// Called before a handle's descriptor is closed: the last instance of a name removes the pipe.
void rt_pipe_closed(int fd) {
    pthread_mutex_lock(&lock);
    for (int i = 0; i < MAX_PIPES; i++) {
        if (!inst[i].path[0] || inst[i].fd != fd) continue;
        int others = 0;
        for (int j = 0; j < MAX_PIPES; j++) others += j != i && inst[j].path[0] && inst[j].listener == inst[i].listener;
        if (!others) { close(inst[i].listener); unlink(inst[i].path); }
        inst[i].path[0] = 0;
        break;
    }
    pthread_mutex_unlock(&lock);
}

static Instance *instance_of(u64 h) {
    intptr_t fd;
    if (!rt_handle_get(h, H_FILE, &fd)) return NULL;
    for (int i = 0; i < MAX_PIPES; i++) if (inst[i].path[0] && inst[i].fd == (int)fd) return &inst[i];
    return NULL;
}

static int accept_into(Instance *p) {
    int c;
    do c = accept(p->listener, NULL, NULL); while (c < 0 && errno == EINTR);
    if (c < 0) return 0;
    dup2(c, p->fd); close(c);
    return 1;
}

typedef struct { Instance *p; u64 ov; } Pending;
static void *accept_later(void *arg) {
    Pending w = *(Pending *)arg; free(arg);
    int ok = accept_into(w.p);
    __atomic_store_n((u64 *)(w.ov), ok ? 0 : 0xC0000001ull, __ATOMIC_SEQ_CST);   // OVERLAPPED.Internal
    if (LD64(w.ov + 24)) rt_signal_event(LD64(w.ov + 24) & ~1ull);
    return NULL;
}

SHIM(CreateNamedPipeA) { RET(create((const char *)A1)); }
SHIM(CreateNamedPipeW) {
    char name[512]; size_t n = 0;
    for (u64 p = A1; LD16(p) && n + 1 < sizeof name; p += 2) name[n++] = LD16(p) < 128 ? (char)LD16(p) : '_';
    name[n] = 0;
    RET(create(name));
}
SHIM(ConnectNamedPipe) {  // (pipe, overlapped)
    Instance *p = instance_of(A1);
    if (!p) { rt_set_last_error(6); RET(0); }
    struct pollfd q = { p->listener, POLLIN, 0 };
    if (poll(&q, 1, 0) > 0) { accept_into(p); rt_set_last_error(535); RET(0); }   // ERROR_PIPE_CONNECTED: success
    if (A2) {
        Pending *w = malloc(sizeof *w); *w = (Pending){ p, A2 };
        ST64(A2, 0x103); ST64(A2 + 8, 0);                                          // STATUS_PENDING
        pthread_t t;
        if (pthread_create(&t, NULL, accept_later, w)) { free(w); rt_set_last_error(8); RET(0); }
        pthread_detach(t);
        rt_set_last_error(997); RET(0);                                            // ERROR_IO_PENDING
    }
    if (!accept_into(p)) { rt_set_last_error(232); RET(0); }
    RET(1);
}
SHIM(DisconnectNamedPipe) {
    Instance *p = instance_of(A1);
    if (!p) { rt_set_last_error(6); RET(0); }
    shutdown(p->fd, SHUT_RDWR);
    dup2(p->listener, p->fd);
    RET(1);
}
static int wait_pipe(const char *name, u32 timeout_ms) {
    char path[104]; struct stat st;
    if (!socket_path(name, path, sizeof path)) return 0;
    u32 limit = timeout_ms == 0xFFFFFFFFu ? 0xFFFFFFFFu : timeout_ms ? timeout_ms : 50;
    for (u32 t = 0;; t += 10) {
        if (!stat(path, &st)) return 1;
        if (t >= limit) return 0;
        usleep(10000);
    }
}
SHIM(WaitNamedPipeA) { if (!wait_pipe((const char *)A1, (u32)A2)) { rt_set_last_error(2); RET(0); } RET(1); }
SHIM(WaitNamedPipeW) {
    char name[512]; size_t n = 0;
    for (u64 p = A1; LD16(p) && n + 1 < sizeof name; p += 2) name[n++] = LD16(p) < 128 ? (char)LD16(p) : '_';
    name[n] = 0;
    if (!wait_pipe(name, (u32)A2)) { rt_set_last_error(2); RET(0); }
    RET(1);
}
SHIM(TransactNamedPipe) {  // (pipe, in, in size, out, out size, *read, overlapped): one write, then one read
    intptr_t fd;
    if (!rt_handle_get(A1, H_FILE, &fd)) { rt_set_last_error(6); RET(0); }
    if (write((int)fd, (void *)A2, (u32)A3) != (ssize_t)(u32)A3) { rt_set_last_error(232); RET(0); }
    ssize_t r = read((int)fd, (void *)A4, (u32)AN(5));
    if (AN(6)) ST32(AN(6), r > 0 ? (u32)r : 0);
    if (r <= 0) { rt_set_last_error(109); RET(0); }
    RET(1);
}

const Shim shims_pipes[] = {
#define E(n) { NULL, #n, sh_##n }
    E(CreateNamedPipeA), E(CreateNamedPipeW), E(ConnectNamedPipe), E(DisconnectNamedPipe), E(WaitNamedPipeA), E(WaitNamedPipeW),
    E(TransactNamedPipe), { NULL, NULL, NULL }
};
