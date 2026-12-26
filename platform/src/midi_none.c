/* Systems the app cannot read MIDI keyboards on yet. See midi_in.h. */
#include "midi_in.h"

int  midi_sys_present(void) { return 0; }
void midi_sys_run(midi_in *m) { (void)m; }
void midi_sys_wake(void) { }
const char *midi_sys_open(int slot, const midi_found *f) { (void)slot; (void)f; return "not supported"; }
void midi_sys_close(int slot) { (void)slot; }
