/* MIDI keyboards on Windows: WinMM, and a notice from the system when a device comes or goes.
 *
 * WinMM gives a port to a callback on a thread of its own. The callback only stamps the message, puts it
 * in a small ring of that port and wakes our thread, for it may not call WinMM itself. All the rest,
 * looking included, is slow (the first look takes a tenth of a second) and is done on our thread. */
#include <initguid.h>
#include <windows.h>
#include <mmsystem.h>
#include <cfgmgr32.h>
#include <devpkey.h>

#include "midi_in.h"

#include "app.h"

#include <string.h>

#ifndef DRV_QUERYDEVICEINTERFACE
#define DRV_QUERYDEVICEINTERFACE 0x80C /* from the driver kit's headers */
#endif

#define RING      256 /* a power of two */
#define RETRY_MS  5000u
#define OUTS_MAX  64

typedef struct win_port {
    HMIDIIN h;
    struct { uint64_t t_us; DWORD msg; } ring[RING];
    SDL_atomic_t head, tail, lost;
} win_port;

static win_port g_port[MIDI_PORTS_MAX];
static HANDLE g_wake;
static SDL_atomic_t g_ready, g_changed;

int midi_sys_present(void) { return 1; }

void midi_sys_wake(void)
{
    if (SDL_AtomicGet(&g_ready))
        SetEvent(g_wake);
}

static void CALLBACK came_in(HMIDIIN h, UINT what, DWORD_PTR user, DWORD_PTR msg, DWORD_PTR ms)
{
    win_port *p = (win_port *)user;
    (void)h;
    (void)ms;
    if (what != MIM_DATA || (msg & 0xFFu) >= 0xF0u) /* clock and sensing are not worth waking up for */
        return;
    const unsigned head = (unsigned)SDL_AtomicGet(&p->head);
    if (head - (unsigned)SDL_AtomicGet(&p->tail) >= RING) {
        SDL_AtomicSet(&p->lost, 1);
    } else {
        p->ring[head & (RING - 1u)].t_us = clock_us();
        p->ring[head & (RING - 1u)].msg = (DWORD)msg;
        SDL_AtomicSet(&p->head, (int)(head + 1u));
    }
    SetEvent(g_wake);
}

static DWORD CALLBACK device_change(HCMNOTIFICATION n, PVOID user, CM_NOTIFY_ACTION act,
                                    PCM_NOTIFY_EVENT_DATA d, DWORD size)
{
    (void)n; (void)user; (void)act; (void)d; (void)size;
    SDL_AtomicSet(&g_changed, 1);
    SetEvent(g_wake);
    return ERROR_SUCCESS;
}

const char *midi_sys_open(int slot, const midi_found *f)
{
    win_port *p = &g_port[slot];
    MMRESULT r;
    SDL_AtomicSet(&p->head, 0);
    SDL_AtomicSet(&p->tail, 0);
    SDL_AtomicSet(&p->lost, 0);
    r = midiInOpen(&p->h, (UINT)f->a, (DWORD_PTR)came_in, (DWORD_PTR)p, CALLBACK_FUNCTION);
    if (r != MMSYSERR_NOERROR) {
        p->h = NULL;
        return r == MMSYSERR_ALLOCATED ? "in use by another program" : "it does not open";
    }
    if (midiInStart(p->h) != MMSYSERR_NOERROR) {
        midiInClose(p->h);
        p->h = NULL;
        return "it does not start";
    }
    return NULL;
}

void midi_sys_close(int slot)
{
    win_port *p = &g_port[slot];
    if (!p->h)
        return;
    midiInStop(p->h);
    midiInReset(p->h);
    midiInClose(p->h); /* no callback comes after this */
    p->h = NULL;
}

/* The id of the box a port or an output is part of. 0 for one of the computer itself: a sound card inside
 * it, or a driver with no device. */
static int box_of(const WCHAR *path, GUID *box)
{
    WCHAR id[MAX_DEVICE_ID_LEN + 1] = L"";
    DEVPROPTYPE type;
    DEVINST dev;
    ULONG n = sizeof id;
    if (CM_Get_Device_Interface_PropertyW(path, &DEVPKEY_Device_InstanceId, &type, (PBYTE)id, &n, 0) != CR_SUCCESS ||
        CM_Locate_DevNodeW(&dev, id, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS)
        return 0;
    n = sizeof *box;
    return CM_Get_DevNode_PropertyW(dev, &DEVPKEY_Device_ContainerId, &type, (PBYTE)box, &n, 0) == CR_SUCCESS &&
           box->Data1 != 0;
}

static int look(midi_in *m)
{
    midi_found f[MIDI_PORTS_MAX];
    GUID out[OUTS_MAX];
    int n = 0, outs = 0;
    const UINT ins = midiInGetNumDevs(), plays = ins ? waveOutGetNumDevs() : 0;
    for (UINT i = 0; i < plays && outs < OUTS_MAX; ++i) {
        WCHAR path[512] = L"";
        if (waveOutMessage((HWAVEOUT)(UINT_PTR)i, DRV_QUERYDEVICEINTERFACE, (DWORD_PTR)path, sizeof path) ==
                MMSYSERR_NOERROR && box_of(path, &out[outs]))
            ++outs;
    }
    for (UINT i = 0; i < ins && n < MIDI_PORTS_MAX; ++i) {
        MIDIINCAPSW c;
        WCHAR path[512] = L"";
        GUID box;
        memset(&f[n], 0, sizeof f[n]);
        if (midiInGetDevCapsW(i, &c, sizeof c) != MMSYSERR_NOERROR)
            continue; /* it went away meanwhile */
        WideCharToMultiByte(CP_UTF8, 0, c.szPname, -1, f[n].name, sizeof f[n].name, NULL, NULL);
        f[n].name[sizeof f[n].name - 1] = '\0';
        if (midiInMessage((HMIDIIN)(UINT_PTR)i, DRV_QUERYDEVICEINTERFACE, (DWORD_PTR)path, sizeof path) ==
                MMSYSERR_NOERROR && path[0]) {
            WideCharToMultiByte(CP_UTF8, 0, path, -1, f[n].key, sizeof f[n].key, NULL, NULL);
            f[n].key[sizeof f[n].key - 1] = '\0';
            if (box_of(path, &box))
                for (int k = 0; k < outs; ++k)
                    f[n].audio |= IsEqualGUID(&box, &out[k]);
        }
        if (!f[n].key[0]) /* a driver that does not tell: the number can move to another port */
            SDL_snprintf(f[n].key, sizeof f[n].key, "%u %s", (unsigned)i, f[n].name);
        f[n].a = (int)i;
        ++n;
    }
    return midi_in_found(m, f, n);
}

/* What has come in, the oldest of all ports first. */
static void drain(midi_in *m)
{
    for (;;) {
        int first = -1;
        uint64_t t = 0;
        for (int i = 0; i < MIDI_PORTS_MAX; ++i) {
            win_port *p = &g_port[i];
            const unsigned tail = (unsigned)SDL_AtomicGet(&p->tail);
            if (!p->h)
                continue;
            if (tail == (unsigned)SDL_AtomicGet(&p->head)) {
                if (SDL_AtomicSet(&p->lost, 0)) /* as if it had said so itself */
                    midi_in_message(m, i, clock_us(), 0xB0, 123, 0);
                continue;
            }
            if (first < 0 || p->ring[tail & (RING - 1u)].t_us < t) {
                first = i;
                t = p->ring[tail & (RING - 1u)].t_us;
            }
        }
        if (first < 0)
            return;
        win_port *p = &g_port[first];
        const unsigned tail = (unsigned)SDL_AtomicGet(&p->tail);
        const DWORD msg = p->ring[tail & (RING - 1u)].msg;
        SDL_AtomicSet(&p->tail, (int)(tail + 1u));
        midi_in_message(m, first, t, (uint8_t)msg, (uint8_t)(msg >> 8), (uint8_t)(msg >> 16));
    }
}

void midi_sys_run(midi_in *m)
{
    /* A port can appear some time after its device, and its sound output later still. */
    static const DWORD after_ms[] = { 0, 250, 1000, 2000, 4000 };
    const size_t looks = sizeof after_ms / sizeof after_ms[0];
    size_t step = looks - 1; /* one look at the start */
    CM_NOTIFY_FILTER filter;
    HCMNOTIFICATION notice = NULL;
    uint64_t since, next;
    int due = 1;
    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!g_wake) {
        printf("midi: no event, no keyboards\n");
        return;
    }
    SDL_AtomicSet(&g_ready, 1);
    memset(&filter, 0, sizeof filter);
    filter.cbSize = sizeof filter;
    filter.Flags = CM_NOTIFY_FILTER_FLAG_ALL_INTERFACE_CLASSES;
    filter.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
    if (CM_Register_Notification(&filter, NULL, device_change, &notice) != CR_SUCCESS)
        printf("midi: the system does not tell of new devices; plug keyboards in before starting\n");
    since = next = clock_us();
    while (!midi_in_quitting(m)) {
        if (SDL_AtomicSet(&g_changed, 0)) {
            since = next = clock_us();
            step = 0;
            due = 1;
        }
        if (due && clock_us() >= next) {
            const int refused = look(m);
            due = ++step < looks || refused;
            if (step < looks)
                next = since + 1000u * (uint64_t)after_ms[step];
            else
                next = clock_us() + 1000u * (uint64_t)RETRY_MS;
        }
        drain(m);
        const uint64_t now = clock_us();
        WaitForSingleObject(g_wake, !due ? INFINITE : next > now ? (DWORD)((next - now) / 1000u) + 1u : 0u);
        drain(m);
    }
    if (notice)
        CM_Unregister_Notification(notice);
    midi_in_found(m, NULL, 0);
}
