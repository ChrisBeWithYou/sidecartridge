/* A band whose tables a test may change: what a style can ask for is tried here before a style does. */
#ifndef SC_TEST_OPEN_TABLES_H
#define SC_TEST_OPEN_TABLES_H

void open_tables_reset(void);                                /* first of all, and to put everything back */
void open_roll(int step, unsigned char roll);                /* a step of sc_band_drum_steps */
void open_comp_flags(int pattern, unsigned char flags);      /* on top of its own */

#endif
