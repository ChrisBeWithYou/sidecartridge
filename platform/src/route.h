/* Output routing through the firmware's sound server.
 *
 * On handheld firmwares the app plays into a sound server, and the server decides
 * which hardware output gets the sound. Opening a USB sound device directly can fail
 * there, so the app asks the server to change its default output instead. This uses
 * the server's command-line tool (pactl); where that is missing, routing is off and
 * nothing here does anything. Every call starts a program and waits for it, up to two seconds when the
 * sound server hangs, so only the thread of route_watch.h calls these; route_installed() and
 * route_hurry() alone are for everybody.
 */
#ifndef SC_ROUTE_H
#define SC_ROUTE_H

#include <stddef.h>

#define ROUTE_NAME_MAX 160
#define ROUTE_MAX_OUTPUTS 8

/* 1 when the tool is there. Starts nothing. */
int route_installed(void);
/* 1 when the last question got no answer in time. */
int route_hung(void);
/* 1: the app is ending, questions are given up after one second, the one being asked included. Any thread. */
void route_hurry(int on);
/* 1 when the sound server answers. */
int route_available(void);
/* Fills names with the server's output names; returns how many. */
int route_list(char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX]);
/* 1 if the sound server lists an output with this exact name. Not limited by the list size. */
int route_exists(const char *name);
/* Current default output; returns 0 on success. */
int route_get_default(char *out, size_t cap);
/* Makes this output the default; playing streams follow. Returns 0 on success. */
int route_set_default(const char *name);
/* The default output's name, and with it in `answer` its volume and whether it is muted, for
 * volume_read(). Returns 0 on success. */
int route_look(char *answer, size_t cap, char name[ROUTE_NAME_MAX]);

/* The sound server's running report of what changes, a line each. */
typedef struct route_report {
    int  pid, fd;
    int  n;         /* read and not given out yet */
    char text[512];
} route_report;
int  route_report_open(route_report *r); /* returns 0 on success */
/* The next line, waiting up to ms for it. 1: there is one, 0: not yet, -1: the report has ended. */
int  route_report_wait(route_report *r, char *line, size_t cap, int ms);
void route_report_close(route_report *r);

/* 1 when the name looks like a USB sound device. */
int route_is_usb(const char *name);

/* What to do about the default output when the app exits. `home` was the default when it
 * started, `cur` is it now ("" = unknown), names are the outputs that exist. An output that
 * has gone (a USB device pulled out while the app ran) is never made the default again: the
 * sound server has already picked another. Pure, unit tested. */
typedef enum {
    ROUTE_HOME_UNKNOWN = 0, /* the start-up default could not be read */
    ROUTE_HOME_ALREADY,     /* it is the default now */
    ROUTE_HOME_GONE,        /* it does not exist any more: leave things as they are */
    ROUTE_HOME_SET          /* make it the default */
} route_home_plan;
route_home_plan route_plan_home(const char *home, const char *cur,
                                char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX], int count);

#endif /* SC_ROUTE_H */
