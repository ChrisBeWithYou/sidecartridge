/* Motion vocabulary: the only eases and durations the interface uses, and the
 * cartridge swap timeline. Pure functions, no SDL, unit tested. */
#ifndef SC_MOTION_H
#define SC_MOTION_H

/* Durations in milliseconds. */
#define T_FRAME 16.0
#define T_XS    64.0   /* label light, emblem reveal */
#define T_S     100.0  /* quick slide, fold */
#define T_M     160.0  /* petal bloom per petal, panel cut-in */
#define T_L     250.0  /* bloom, screen enter, glide */
#define T_XL    400.0  /* hard ceiling for any interface animation */

/* Clamps u to 0..1. */
double ease_clamp(double u);
/* Arriving or settling: 1 - (1 - u)^3. */
double ease_out(double u);
/* Leaving, ejecting, falling: u^3. */
double ease_in(double u);
/* e to the x. Written out here because the C library's exp and expf carry a newer
 * symbol version than the oldest firmware the port supports. Good to about 1e-9
 * relative over the range the interface uses; 0 below -700. */
double motion_exp(double x);

/* Beat pulse decay: exp(-t / (beat / 4)), 1 at t = 0. t and beat in ms. */
double ease_decay(double t_ms, double beat_ms);
/* Progress of an animation that started at start_ms and lasts dur_ms, clamped. */
double motion_progress(double now_ms, double start_ms, double dur_ms);
/* Linear interpolation. */
double motion_lerp(double a, double b, double u);
/* One beat in ms at a tempo. */
double motion_beat_ms(double bpm);

/* ---- Cartridge swap (normal and quick variants) ------------------------------ */

#define SWAP_RISE     24.0  /* px the cartridge lifts out of the socket */
#define SWAP_OVERSHOOT 2.0  /* px the seat overshoots for one frame */

/* Phase boundaries of the normal swap, in ms from the press. */
#define SWAP_EJECT_END  90.0
#define SWAP_SLIDE_END  210.0
#define SWAP_SEAT_END   290.0
#define SWAP_THUNK_END  306.0
#define SWAP_FLASH_END  322.0
#define SWAP_LIGHT_END  386.0
/* Quick variant: slide at seated height, then light. */
#define SWAP_QUICK_SLIDE_END 100.0
#define SWAP_QUICK_LIGHT_END 164.0

typedef enum {
    SWAP_IDLE = 0, SWAP_EJECT, SWAP_SLIDE, SWAP_SEAT, SWAP_THUNK, SWAP_FLASH, SWAP_LIGHT,
    SWAP_DONE
} swap_phase;

/* Where everything is at one moment of a swap. Offsets are in pixels relative to
 * the seated position; slide_w is the distance between neighbouring sockets. */
typedef struct swap_pose {
    swap_phase phase;
    int    old_visible, new_visible;
    double old_dx, old_dy;    /* dy < 0 is up */
    double new_dx, new_dy;
    double socket_dy;         /* thunk: socket and cartridge 2 px lower */
    double light;             /* new label: 0 unlit .. 1 fully lit */
    int    flash;             /* label white, band inverted */
    double teeth;             /* -1 old values, 0..1 full length settling to macros */
} swap_pose;

/* dir: -1 the new cartridge comes from the left (L1), +1 from the right (R1).
 * quick: the quick variant. t_ms: time since the press. */
void swap_eval(int dir, int quick, double slide_w, double t_ms, swap_pose *out);
/* Total length of a variant in ms. */
double swap_length(int quick);

#endif /* SC_MOTION_H */
