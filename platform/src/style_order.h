/* The order in which the app shows the styles: in families, so that neighbours sound related, the
 * families too, and the last one leads round to the first. Every step to the next style and every
 * "13 OF 32" reads this. The numbers of the styles are the core's and never change here; songs store
 * them by id. A new style takes its place in the table in style_order.c: until it has one it stands in a
 * family of its own at the end, and test_picker fails with its name. A line for a style that the core
 * does not have yet is passed over. No SDL; one thread. */
#ifndef STYLE_ORDER_H
#define STYLE_ORDER_H

#include <stddef.h>
#include <stdint.h>

/* Neighbours are related, round and round. */
typedef enum {
    STYLES_SOUL = 0, STYLES_HIPHOP, STYLES_DANCE, STYLES_SCREEN, STYLES_ROCK, STYLES_ROOTS, STYLES_JAZZ,
    STYLES_LATIN, STYLES_AFRO,
    STYLES_MORE, /* those without a line in the table */
    STYLES_FAMILIES
} style_family;

#define STYLE_ORDER_MAX 128 /* more than a song's sound picks can count */

typedef struct style_order {
    int     count;
    int     style[STYLE_ORDER_MAX];  /* by place: its number in the core */
    uint8_t family[STYLE_ORDER_MAX]; /* by place: style_family */
} style_order;

/* The order of `count` styles whose ids id_of() gives. */
void style_order_make(style_order *o, int count, const char *(*id_of)(int style));
int  style_order_place(const style_order *o, int style);         /* -1 for one that is not there */
int  style_order_jump(const style_order *o, int style, int dir); /* see style_jump */
/* The i-th line of the table, NULL past the last. */
const char *style_order_line(int i);

/* The same for the core's own styles. */
int  style_at(int place);             /* it wraps both ways */
int  style_place(int style);          /* from 0; -1 without a style */
/* The style after or before this one, round. Without a style (-1): the first one, or the last. */
int  style_step(int style, int dir);
/* The first style of the family after this one's or before it, round. Without a style: of the first
 * family, or of the last. */
int  style_jump(int style, int dir);
const char *style_family_name(int family);
/* "SOUL 1 OF 5": the family and the place in it. Nothing without a style. */
void style_family_text(int style, char *out, size_t cap);

#endif
