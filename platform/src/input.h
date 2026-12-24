/* Input: SDL game controllers and the desktop keyboard, merged into logical buttons. */
#ifndef SC_INPUT_H
#define SC_INPUT_H

#include "app.h"

#include <SDL.h>

#define INPUT_MAX_PADS   4
#define INPUT_HISTORY    8
#define INPUT_MAX_EVENTS 32 /* logical events produced by one SDL event, at most */

enum { SRC_KEYBOARD = 0, SRC_PAD = 1, SRC_SIMULATED = 2 };

typedef struct input_event {
    uint64_t t_us;    /* monotonic time the event was handled */
    uint32_t sdl_ms;  /* SDL's own event timestamp */
    uint8_t  button;  /* app_button */
    uint8_t  down;
    uint8_t  source;  /* SRC_KEYBOARD, SRC_PAD or SRC_SIMULATED */
} input_event;

typedef struct input_pad {
    SDL_GameController *gc;
    SDL_JoystickID      id;
    uint32_t            mask;
    uint8_t             l2_on, r2_on; /* trigger hysteresis */
    char                name[64];
} input_pad;

typedef struct input_state {
    int        face_swap;
    int        keyboard;
    uint32_t   kb_mask;
    uint32_t   sim_mask;      /* presses injected by --self-test */
    uint32_t   mask;          /* union of every source */
    input_pad  pads[INPUT_MAX_PADS];
    int        pad_count;
    input_event history[INPUT_HISTORY];
    int        history_head, history_count;
    FILE      *log;
    uint32_t   total_events;
} input_state;

void input_init(input_state *in, int face_swap, int keyboard, const char *log_path);
void input_shutdown(input_state *in);

/* Feeds one SDL event. Writes the logical button changes it causes to out and
 * returns how many. Also handles controller hot-plug. */
int input_handle(input_state *in, const SDL_Event *ev, uint64_t now_us,
                 input_event out[INPUT_MAX_EVENTS]);

/* Injects a simulated press or release (used by --self-test). */
int input_inject(input_state *in, int button, int down, uint64_t now_us,
                 input_event out[INPUT_MAX_EVENTS]);

static inline int input_held(const input_state *in, int b) { return (in->mask >> b) & 1u; }

#endif /* SC_INPUT_H */
