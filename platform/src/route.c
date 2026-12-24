#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* popen */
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

/* The server's socket lives under XDG_RUNTIME_DIR; some firmwares leave it unset for
 * ports and keep the socket in /var/run. */
#define ROUTE_ENV "export LANG=C XDG_RUNTIME_DIR=\"${XDG_RUNTIME_DIR:-/var/run}\"; "

static int run_lines(const char *cmd, char *buf, size_t cap)
{
    FILE *p = popen(cmd, "r");
    if (!p) return -1;
    size_t n = fread(buf, 1, cap - 1, p);
    buf[n] = '\0';
    int rc = pclose(p);
    return rc == 0 ? (int)n : -1;
}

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

int route_default_volume(void)
{
    char buf[512];
    if (run_lines(ROUTE_ENV "pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null", buf, sizeof buf) <= 0)
        return -1;
    const char *pct = strchr(buf, '%');
    if (!pct) return -1;
    const char *p = pct;
    while (p > buf && p[-1] >= '0' && p[-1] <= '9') --p;
    return p < pct ? atoi(p) : -1;
}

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
int route_default_volume(void) { return -1; }
int route_is_usb(const char *name) { (void)name; return 0; }

#endif
