#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* posix_spawn, poll, clock_gettime */
#endif
#include "route.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

route_home_plan route_plan_home(const char *home, const char *cur,
                                char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX], int count)
{
    if (!home || !*home)
        return ROUTE_HOME_UNKNOWN;
    if (cur && !strcmp(home, cur))
        return ROUTE_HOME_ALREADY;
    for (int i = 0; i < count && i < ROUTE_MAX_OUTPUTS; ++i)
        if (!strcmp(home, names[i]))
            return ROUTE_HOME_SET;
    return ROUTE_HOME_GONE;
}

#ifdef __linux__

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdatomic.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#define ANSWER_MS 2000 /* a question that takes longer is given up, */
#define HURRY_MS  1000 /* and sooner when the app wants to end */

/* The server's socket lives under XDG_RUNTIME_DIR; some firmwares leave it unset for
 * ports and keep the socket in /var/run. */
#define ROUTE_ENV "export LC_ALL=C LANG=C XDG_RUNTIME_DIR=\"${XDG_RUNTIME_DIR:-/var/run}\"; "

static int hung;
static atomic_int hurry;

static long long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* Starts a shell command in a process group of its own, so that all of it can be ended, and gives the end
 * of a pipe to read what it prints. */
static int start(const char *cmd, route_report *r)
{
    int p[2];
    pid_t pid = -1;
    char sh[] = "sh", c[] = "-c", *text = strdup(cmd);
    char *argv[] = { sh, c, text, NULL };
    posix_spawn_file_actions_t files;
    posix_spawnattr_t attr;
    memset(r, 0, sizeof *r);
    r->fd = r->pid = -1;
    if (!text || pipe(p) != 0) {
        free(text);
        return -1;
    }
    (void)fcntl(p[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(p[1], F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, p[1], STDOUT_FILENO);
    posix_spawnattr_init(&attr);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&attr, 0);
    const int bad = posix_spawn(&pid, "/bin/sh", &files, &attr, argv, environ);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&files);
    free(text);
    close(p[1]);
    if (bad) {
        close(p[0]);
        return -1;
    }
    r->fd = p[0];
    r->pid = (int)pid;
    return 0;
}

/* Returns 1 when it ended by itself and well. */
static int finish(route_report *r, int end_it)
{
    int how = -1;
    close(r->fd);
    if (end_it)
        kill(-(pid_t)r->pid, SIGKILL);
    while (waitpid((pid_t)r->pid, &how, 0) < 0)
        if (errno != EINTR)
            return 0;
    r->fd = r->pid = -1;
    return WIFEXITED(how) && WEXITSTATUS(how) == 0;
}

/* 1: there is something to read, or the end. 0: not within ms. */
static int readable(int fd, long long ms)
{
    struct pollfd f = { fd, POLLIN, 0 };
    return poll(&f, 1, ms > 0 ? (int)ms : 0) > 0;
}

static int run_lines(const char *cmd, char *buf, size_t cap)
{
    route_report r;
    size_t n = 0;
    const long long began = now_ms();
    buf[0] = '\0';
    if (start(cmd, &r) != 0)
        return -1;
    for (;;) {
        char more[256];
        const long long left = began + (atomic_load(&hurry) ? HURRY_MS : ANSWER_MS) - now_ms();
        if (left <= 0) {
            hung = 1;
            finish(&r, 1);
            return -1;
        }
        if (!readable(r.fd, left < 100 ? left : 100)) /* somebody may be in a hurry by then */
            continue;
        const ssize_t got = read(r.fd, more, sizeof more);
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            break;
        const size_t room = cap - 1 - n, take = (size_t)got < room ? (size_t)got : room;
        memcpy(buf + n, more, take); /* what does not fit is left out */
        n += take;
    }
    buf[n] = '\0';
    hung = 0;
    return finish(&r, 0) ? (int)n : -1;
}

int route_hung(void) { return hung; }

void route_hurry(int on) { atomic_store(&hurry, on); }

/* Output names go into a shell command, so only plain characters are accepted. */
static int name_safe(const char *s)
{
    if (!s || !*s || strlen(s) >= ROUTE_NAME_MAX) return 0;
    for (; *s; ++s) {
        char c = *s;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '.' || c == '_' || c == '-'))
            return 0;
    }
    return 1;
}

int route_available(void)
{
    char buf[256];
    return run_lines(ROUTE_ENV "pactl get-default-sink 2>/dev/null", buf, sizeof buf) > 0;
}

int route_list(char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX])
{
    char buf[4096];
    if (run_lines(ROUTE_ENV "pactl list short sinks 2>/dev/null | cut -f2", buf, sizeof buf) < 0)
        return 0;
    int n = 0;
    for (char *line = strtok(buf, "\n"); line && n < ROUTE_MAX_OUTPUTS; line = strtok(NULL, "\n"))
        if (name_safe(line)) {
            strcpy(names[n], line);
            ++n;
        }
    return n;
}

int route_exists(const char *name)
{
    if (!name_safe(name)) return 0;
    char cmd[ROUTE_NAME_MAX + 160], buf[64];
    snprintf(cmd, sizeof cmd,
             ROUTE_ENV "pactl list short sinks 2>/dev/null | cut -f2 | grep -qxF -- %s", name);
    return run_lines(cmd, buf, sizeof buf) >= 0;
}

int route_get_default(char *out, size_t cap)
{
    char buf[512];
    if (run_lines(ROUTE_ENV "pactl get-default-sink 2>/dev/null", buf, sizeof buf) <= 0)
        return -1;
    buf[strcspn(buf, "\r\n")] = '\0';
    if (!name_safe(buf) || strlen(buf) >= cap) return -1;
    strcpy(out, buf);
    return 0;
}

int route_set_default(const char *name)
{
    if (!name_safe(name)) return -1;
    char cmd[ROUTE_NAME_MAX + 128], buf[64];
    snprintf(cmd, sizeof cmd, ROUTE_ENV "pactl set-default-sink %s 2>&1", name);
    return run_lines(cmd, buf, sizeof buf) < 0 ? -1 : 0;
}

int route_look(char *answer, size_t cap, char name[ROUTE_NAME_MAX])
{
    if (run_lines(ROUTE_ENV "pactl get-default-sink 2>/dev/null && pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null && "
                            "{ pactl get-sink-mute @DEFAULT_SINK@ 2>/dev/null || true; }", answer, cap) <= 0)
        return -1;
    const size_t n = strcspn(answer, "\r\n");
    if (n >= ROUTE_NAME_MAX)
        return -1;
    memset(name, 0, ROUTE_NAME_MAX);
    memcpy(name, answer, n);
    return name_safe(name) ? 0 : -1;
}

int route_installed(void)
{
    const char *p = getenv("PATH");
    while (p && *p) {
        char file[512];
        const size_t n = strcspn(p, ":");
        if (n && n < sizeof file - 8) {
            memcpy(file, p, n);
            memcpy(file + n, "/pactl", 7);
            if (access(file, X_OK) == 0)
                return 1;
        }
        p += n + (p[n] == ':');
    }
    return 0;
}

/* exec: no shell stays behind it. When the app is killed from outside it ends with the next thing it says,
 * because nobody reads that any more. */
int route_report_open(route_report *r) { return start(ROUTE_ENV "exec pactl subscribe 2>/dev/null", r); }

int route_report_wait(route_report *r, char *line, size_t cap, int ms)
{
    for (;;) {
        char *end = memchr(r->text, '\n', (size_t)r->n);
        if (end || r->n == (int)sizeof r->text) { /* a line as long as that is nothing we know */
            const size_t n = end ? (size_t)(end - r->text) : (size_t)r->n, take = n < cap - 1 ? n : cap - 1;
            memcpy(line, r->text, take);
            line[take] = '\0';
            r->n -= (int)n + (end != NULL);
            memmove(r->text, r->text + n + (end != NULL), (size_t)r->n);
            return 1;
        }
        if (!readable(r->fd, ms))
            return 0;
        const ssize_t got = read(r->fd, r->text + r->n, sizeof r->text - (size_t)r->n);
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            return -1;
        r->n += (int)got;
        ms = 0;
    }
}

void route_report_close(route_report *r) { finish(r, 1); }

int route_is_usb(const char *name)
{
    return name && (strstr(name, ".usb-") || strstr(name, "_usb_") || strstr(name, "usb-"));
}

#else /* not Linux: no sound-server routing */

int route_available(void) { return 0; }
int route_list(char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX]) { (void)names; return 0; }
int route_exists(const char *name) { (void)name; return 0; }
int route_get_default(char *out, size_t cap) { (void)out; (void)cap; return -1; }
int route_set_default(const char *name) { (void)name; return -1; }
int route_look(char *answer, size_t cap, char name[ROUTE_NAME_MAX]) { (void)answer; (void)cap; (void)name; return -1; }
int route_installed(void) { return 0; }
int route_hung(void) { return 0; }
void route_hurry(int on) { (void)on; }
int route_report_open(route_report *r) { (void)r; return -1; }
int route_report_wait(route_report *r, char *line, size_t cap, int ms) { (void)r; (void)line; (void)cap; (void)ms; return -1; }
void route_report_close(route_report *r) { (void)r; }
int route_is_usb(const char *name) { (void)name; return 0; }

#endif
