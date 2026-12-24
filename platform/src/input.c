/* Input. Controllers go through SDL's game controller API, so the mapping comes
 * from SDL_GAMECONTROLLERCONFIG (set by PortMaster launch scripts) or SDL's own
 * database. The SDL button names are positional: A is South, B East, X West,
 * Y North. A device whose mapping follows printed labels instead is fixed with
 * the single face_swap option. */
#include "input.h"

#include <stdlib.h>
#include <string.h>

#define TRIGGER_ON  16000
#define TRIGGER_OFF 8000

static int count_lines(const char *s)
{
    int n = 0, in_line = 0;
    for (; *s; ++s) {
        if (*s == '\n') { if (in_line) ++n; in_line = 0; }
        else if (*s != '\r' && *s != ' ') in_line = 1;
    }
    return n + in_line;
}

void input_init(input_state *in, int face_swap, int keyboard, const char *log_path)
{
    memset(in, 0, sizeof *in);
    in->face_swap = face_swap;
    in->keyboard = keyboard;

    const char *env = SDL_getenv("SDL_GAMECONTROLLERCONFIG");
    const char *file = SDL_getenv("SDL_GAMECONTROLLERCONFIG_FILE");
    if (env && *env) {
        printf("input: SDL_GAMECONTROLLERCONFIG set (%d mapping line(s)), read by SDL at init\n",
               count_lines(env));
    } else if (file && *file) {
        int added = SDL_GameControllerAddMappingsFromFile(file);
        printf("input: SDL_GAMECONTROLLERCONFIG_FILE %s: %d mapping(s) added%s%s\n", file,
               added < 0 ? 0 : added, added < 0 ? ", error: " : "", added < 0 ? SDL_GetError() : "");
    } else {
        printf("input: no controller mapping in the environment, using SDL's database\n");
    }
    printf("input: %d controller mapping(s) known, face_swap %d, keyboard %s\n",
           SDL_GameControllerNumMappings(), face_swap, keyboard ? "on" : "off");

    if (log_path && *log_path) {
        in->log = fopen(log_path, "w");
        if (!in->log) {
            fprintf(stderr, "input: cannot open input log %s\n", log_path);
        } else {
            fprintf(in->log, "# sidecartridge input log\n"
                             "# t_us = monotonic time the event was handled, in microseconds\n"
                             "# sdl_ms = SDL's event timestamp in milliseconds\n"
                             "t_us,button,state,source,sdl_ms\n");
            fflush(in->log);
            printf("input: logging button events to %s\n", log_path);
        }
    }
}

void input_shutdown(input_state *in)
{
    for (int i = 0; i < in->pad_count; ++i)
        if (in->pads[i].gc) SDL_GameControllerClose(in->pads[i].gc);
    in->pad_count = 0;
    if (in->log) {
        fclose(in->log);
        in->log = NULL;
    }
}

static int map_pad_button(int b, int swap)
{
    switch (b) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:       return BTN_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return BTN_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return BTN_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return BTN_RIGHT;
    case SDL_CONTROLLER_BUTTON_A:             return swap ? BTN_EAST : BTN_SOUTH;
    case SDL_CONTROLLER_BUTTON_B:             return swap ? BTN_SOUTH : BTN_EAST;
    case SDL_CONTROLLER_BUTTON_X:             return swap ? BTN_NORTH : BTN_WEST;
    case SDL_CONTROLLER_BUTTON_Y:             return swap ? BTN_WEST : BTN_NORTH;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return BTN_L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return BTN_R1;
    case SDL_CONTROLLER_BUTTON_START:         return BTN_START;
    case SDL_CONTROLLER_BUTTON_BACK:          return BTN_SELECT;
    default:                                  return -1;
    }
}

static int map_key(SDL_Keycode k)
{
    switch (k) {
    case SDLK_UP:       return BTN_UP;
    case SDLK_DOWN:     return BTN_DOWN;
    case SDLK_LEFT:     return BTN_LEFT;
    case SDLK_RIGHT:    return BTN_RIGHT;
    case SDLK_i:        return BTN_NORTH;
    case SDLK_l:        return BTN_EAST;
    case SDLK_k:        return BTN_SOUTH;
    case SDLK_j:        return BTN_WEST;
    case SDLK_q:        return BTN_L1;
    case SDLK_w:        return BTN_L2;
    case SDLK_o:        return BTN_R2;
    case SDLK_p:        return BTN_R1;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return BTN_START;
    case SDLK_RSHIFT:
    case SDLK_TAB:      return BTN_SELECT;
    default:            return -1;
    }
}

static uint32_t combined_mask(const input_state *in)
{
    uint32_t m = in->kb_mask | in->sim_mask;
    for (int i = 0; i < in->pad_count; ++i)
        m |= in->pads[i].mask;
    return m;
}

/* Sets one bit in one source and emits a logical event if the union changed. */
static void set_bit(input_state *in, uint32_t *src_mask, int b, int down, uint8_t source,
                    uint64_t now_us, uint32_t sdl_ms, input_event *out, int *n)
{
    if (b < 0) return;
    uint32_t bit = 1u << b;
    if (down) *src_mask |= bit; else *src_mask &= ~bit;
    uint32_t m = combined_mask(in);
    if ((m & bit) == (in->mask & bit)) {
        in->mask = m;
        return;
    }
    in->mask = m;
    input_event e;
    e.t_us = now_us;
    e.sdl_ms = sdl_ms;
    e.button = (uint8_t)b;
    e.down = (uint8_t)(down != 0);
    e.source = source;
    if (*n < INPUT_MAX_EVENTS) out[(*n)++] = e;
    in->history[in->history_head] = e;
    in->history_head = (in->history_head + 1) % INPUT_HISTORY;
    if (in->history_count < INPUT_HISTORY) ++in->history_count;
    ++in->total_events;
    if (in->log) {
        fprintf(in->log, "%llu,%s,%s,%s,%u\n", (unsigned long long)now_us, button_name(b),
                down ? "down" : "up",
                source == SRC_PAD ? "pad" : source == SRC_KEYBOARD ? "keyboard" : "simulated", sdl_ms);
        fflush(in->log); /* the launcher may kill us; keep every line */
    }
}

static input_pad *find_pad(input_state *in, SDL_JoystickID id)
{
    for (int i = 0; i < in->pad_count; ++i)
        if (in->pads[i].id == id) return &in->pads[i];
    return NULL;
}

static void pad_added(input_state *in, int device_index)
{
    if (in->pad_count >= INPUT_MAX_PADS) return;
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(device_index);
    if (find_pad(in, id)) return;
    SDL_GameController *gc = SDL_GameControllerOpen(device_index);
    if (!gc) {
        fprintf(stderr, "input: cannot open controller %d: %s\n", device_index, SDL_GetError());
        return;
    }
    input_pad *p = &in->pads[in->pad_count++];
    memset(p, 0, sizeof *p);
    p->gc = gc;
    p->id = id;
    const char *name = SDL_GameControllerName(gc);
    SDL_strlcpy(p->name, name ? name : "controller", sizeof p->name);
    char guid[64];
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device_index), guid, sizeof guid);
    char *mapping = SDL_GameControllerMapping(gc);
    printf("input: controller added: %s (guid %s)\n", p->name, guid);
    if (mapping) {
        printf("input:   mapping: %s\n", mapping);
        SDL_free(mapping);
    }
}

static void pad_removed(input_state *in, SDL_JoystickID id, uint64_t now_us, uint32_t sdl_ms,
                        input_event *out, int *n)
{
    for (int i = 0; i < in->pad_count; ++i) {
        if (in->pads[i].id != id) continue;
        input_pad *p = &in->pads[i];
        for (int b = 0; b < BTN_COUNT; ++b)
            if (p->mask & (1u << b))
                set_bit(in, &p->mask, b, 0, SRC_PAD, now_us, sdl_ms, out, n);
        printf("input: controller removed: %s\n", p->name);
        SDL_GameControllerClose(p->gc);
        in->pads[i] = in->pads[in->pad_count - 1];
        --in->pad_count;
        return;
    }
}

int input_handle(input_state *in, const SDL_Event *ev, uint64_t now_us,
                 input_event out[INPUT_MAX_EVENTS])
{
    int n = 0;
    switch (ev->type) {
    case SDL_CONTROLLERDEVICEADDED:
        pad_added(in, ev->cdevice.which);
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        pad_removed(in, ev->cdevice.which, now_us, ev->cdevice.timestamp, out, &n);
        break;
    case SDL_JOYDEVICEADDED:
        if (!SDL_IsGameController(ev->jdevice.which)) {
            char guid[64];
            SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(ev->jdevice.which), guid, sizeof guid);
            const char *name = SDL_JoystickNameForIndex(ev->jdevice.which);
            printf("input: joystick without a controller mapping ignored: %s (guid %s)\n",
                   name ? name : "?", guid);
        }
        break;
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP: {
        input_pad *p = find_pad(in, ev->cbutton.which);
        if (!p) break;
        set_bit(in, &p->mask, map_pad_button(ev->cbutton.button, in->face_swap),
                ev->type == SDL_CONTROLLERBUTTONDOWN, SRC_PAD, now_us, ev->cbutton.timestamp, out, &n);
        break;
    }
    case SDL_CONTROLLERAXISMOTION: {
        input_pad *p = find_pad(in, ev->caxis.which);
        if (!p) break;
        int v = ev->caxis.value;
        if (ev->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
            int on = p->l2_on ? v > TRIGGER_OFF : v > TRIGGER_ON;
            if (on != p->l2_on) {
                p->l2_on = (uint8_t)on;
                set_bit(in, &p->mask, BTN_L2, on, SRC_PAD, now_us, ev->caxis.timestamp, out, &n);
            }
        } else if (ev->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
            int on = p->r2_on ? v > TRIGGER_OFF : v > TRIGGER_ON;
            if (on != p->r2_on) {
                p->r2_on = (uint8_t)on;
                set_bit(in, &p->mask, BTN_R2, on, SRC_PAD, now_us, ev->caxis.timestamp, out, &n);
            }
        }
        /* Analog sticks are optional on these devices and unused in this milestone. */
        break;
    }
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (!in->keyboard || ev->key.repeat) break;
        set_bit(in, &in->kb_mask, map_key(ev->key.keysym.sym), ev->type == SDL_KEYDOWN,
                SRC_KEYBOARD, now_us, ev->key.timestamp, out, &n);
        break;
    default:
        break;
    }
    return n;
}

int input_inject(input_state *in, int button, int down, uint64_t now_us,
                 input_event out[INPUT_MAX_EVENTS])
{
    int n = 0;
    set_bit(in, &in->sim_mask, button, down, SRC_SIMULATED, now_us, SDL_GetTicks(), out, &n);
    return n;
}
