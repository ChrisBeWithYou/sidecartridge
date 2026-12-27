/* The thread that asks the sound server, against a made-up one: a script of the same name first in PATH, which
 * reads its volume and its outputs from files in a folder of this test. Linux only. */
#define _POSIX_C_SOURCE 200809L
#define SDL_MAIN_HANDLED
#include "route_watch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures, checks;
#define CHECK(c) \
    do { \
        ++checks; \
        if (!(c)) { \
            ++failures; \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #c); \
        } \
    } while (0)

static char dir[] = "/tmp/route-XXXXXX";

/* news: a count that goes up; down: it has stopped; hang: it takes questions and never answers. */
static const char *const server =
    "#!/bin/sh\n"
    "D=\"$(dirname \"$0\")\"\n"
    "echo \"$1\" >> \"$D/asked\"\n"
    "[ -e \"$D/down\" ] && exit 1\n"
    "[ -e \"$D/hang\" ] && exec sleep 30\n"
    "case \"$1\" in\n"
    "get-default-sink) cat \"$D/sink\" ;;\n"
    "get-sink-volume) V=\"$(cat \"$D/vol\")\"\n"
    "  echo \"Volume: front-left: 1 /  $V% / -1.00 dB,   front-right: 1 /  $V% / -1.00 dB\"\n"
    "  echo '        balance 0.00' ;;\n"
    "get-sink-mute) echo \"Mute: $(cat \"$D/mute\")\" ;;\n"
    "set-default-sink) echo \"$2\" > \"$D/sink\" ;;\n"
    "list) printf '1\\tout.speaker\\tx\\n'; [ -e \"$D/usb\" ] && printf '2\\tout.usb-dac\\tx\\n'; exit 0 ;;\n"
    "subscribe) echo $$ > \"$D/pid\"; N=\"$(cat \"$D/news\")\"\n"
    "  while [ ! -e \"$D/down\" ]; do\n"
    "    M=\"$(cat \"$D/news\")\"\n"
    "    if [ \"$M\" != \"$N\" ]; then N=\"$M\"; echo \"Event 'change' on sink #1\"; fi\n"
    "    echo \"Event 'new' on client #7\"\n"
    "    sleep 0.02\n"
    "  done ;;\n"
    "esac\n";

static void put(const char *name, const char *text)
{
    char path[128], tmp[128];
    snprintf(tmp, sizeof tmp, "%s/.new", dir);
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(tmp, "w");
    if (!f)
        exit(2);
    fputs(text, f);
    fclose(f);
    if (rename(tmp, path) != 0)
        exit(2);
}

static void gone(const char *name)
{
    char path[128];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    (void)remove(path);
}

static void get(const char *name, char *out, size_t cap)
{
    char path[128];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "r");
    out[0] = '\0';
    if (f && !fgets(out, (int)cap, f))
        out[0] = '\0';
    if (f)
        fclose(f);
    out[strcspn(out, "\n")] = '\0';
}

static int questions(void)
{
    char path[128];
    int c, n = 0;
    snprintf(path, sizeof path, "%s/asked", dir);
    FILE *f = fopen(path, "r");
    while (f && (c = fgetc(f)) != EOF)
        n += c == '\n';
    if (f)
        fclose(f);
    return n;
}

static route_watch w;
static route_state s;

/* Until the volume is this one (-1: not known), as the main thread sees it frame by frame. How long, in ms, or -1. */
static int until(int want, int most)
{
    const Uint32 t = SDL_GetTicks();
    while ((int)(SDL_GetTicks() - t) < most) {
        (void)route_watch_take(&w, &s);
        if (s.available && (want < 0 ? !s.volume.known : s.volume.known && s.volume.high == want))
            return (int)(SDL_GetTicks() - t);
        SDL_Delay(5);
    }
    return -1;
}

static void change(const char *vol, int news)
{
    char n[16];
    put("vol", vol);
    snprintf(n, sizeof n, "%d\n", news);
    put("news", n);
}

int main(void)
{
    char path[1024], text[64];
    if (!mkdtemp(dir))
        return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    setenv("PATH", "/nowhere", 1);
    CHECK(!route_installed() && !route_watch_start(&w)); /* no tool: no thread */
    CHECK(!route_watch_take(&w, &s));
    route_watch_stop(&w);

    put("pactl", server);
    snprintf(path, sizeof path, "%s/pactl", dir);
    if (chmod(path, 0755) != 0)
        return 2;
    snprintf(path, sizeof path, "%s:/usr/bin:/bin", dir);
    setenv("PATH", path, 1);
    put("sink", "out.speaker\n");
    put("mute", "no\n");
    change("50\n", 0);
    CHECK(route_installed() && route_watch_start(&w));
    CHECK(until(50, 5000) >= 0 && !strcmp(s.name, "out.speaker") && !s.volume.muted);
    SDL_Delay(1500); /* the report runs, and the question after it began is over */

    /* noticed from the report, not from a question now and then */
    change("62\n", 1);
    int ms = until(62, 3000);
    printf("noticed after %d ms\n", ms);
    CHECK(ms >= 0 && ms < 1000);
    put("mute", "yes\n");
    change("62\n", 2);
    for (int i = 0; i < 200 && !s.volume.muted; ++i, SDL_Delay(5))
        (void)route_watch_take(&w, &s);
    CHECK(s.volume.muted && s.volume.high == 62);
    put("mute", "no\n");
    change("100\n", 3);
    CHECK(until(100, 3000) >= 0);

    /* programs that come and go are no reason to ask */
    SDL_Delay(300);
    const int before = questions();
    SDL_Delay(1500);
    CHECK(questions() - before <= 3);

    /* a USB output comes: moved to, and told as another output */
    const int output = s.output;
    put("usb", "");
    route_watch_usb(&w, 8);
    for (int i = 0; i < 600 && strcmp(s.name, "out.usb-dac"); ++i, SDL_Delay(5))
        (void)route_watch_take(&w, &s);
    CHECK(!strcmp(s.name, "out.usb-dac") && s.output == output + 1);
    route_watch_step(&w, 1);
    for (int i = 0; i < 600 && strcmp(s.name, "out.speaker"); ++i, SDL_Delay(5))
        (void)route_watch_take(&w, &s);
    CHECK(!strcmp(s.name, "out.speaker") && s.output == output + 2);
    route_watch_step(&w, -1);

    /* the sound server restarts */
    put("down", "");
    CHECK(until(-1, 3000) >= 0);
    gone("down");
    CHECK(until(100, 4000) >= 0);
    SDL_Delay(3000);
    change("70\n", 4);
    ms = until(70, 3000);
    printf("after a restart noticed after %d ms\n", ms);
    CHECK(ms >= 0 && ms < 1000);

    /* the end: the output is back, and the report's program is gone */
    Uint32 t = SDL_GetTicks();
    route_watch_stop(&w);
    CHECK(SDL_GetTicks() - t < 2000);
    get("sink", text, sizeof text);
    CHECK(!strcmp(text, "out.speaker"));
    get("pid", text, sizeof text);
    snprintf(path, sizeof path, "/proc/%s", text);
    CHECK(text[0] && access(path, F_OK) != 0);

    /* a sound server that hangs does not keep the app from ending */
    memset(&s, 0, sizeof s);
    CHECK(route_watch_start(&w) && until(70, 5000) >= 0);
    put("hang", "");
    change("71\n", 5);
    SDL_Delay(300);
    t = SDL_GetTicks();
    route_watch_stop(&w);
    ms = (int)(SDL_GetTicks() - t);
    printf("ended after %d ms with a sound server that hangs\n", ms);
    CHECK(ms < 6000);

    static const char *const all[] = { "pactl", "sink", "vol", "mute", "news", "usb", "asked", "pid", "hang", "down" };
    for (int i = 0; i < (int)(sizeof all / sizeof all[0]); ++i)
        gone(all[i]);
    (void)rmdir(dir);
    printf("test_route_watch: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
