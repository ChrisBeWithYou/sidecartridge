/* The order in which the app shows the chips: by generation, then by the year of the chip each
 * is modelled on, and the wavetable engine, which is modern, always last. Every list of chips
 * and every step to the next one reads this. The ids (sc_engine_id) are stored in songs and never
 * change; only this order does. A new engine takes its place in the table in chip_order.c, before
 * the wavetable one; test_picker fails until it has one. No SDL. */
#ifndef CHIP_ORDER_H
#define CHIP_ORDER_H

int chip_at(int place);             /* the engine at a place, 0 the oldest; it wraps both ways */
int chip_place(int engine);         /* the place of an engine; 0 for one that does not exist */
int chip_step(int engine, int by);  /* so many places on (or back, below 0), round and round */

#endif
