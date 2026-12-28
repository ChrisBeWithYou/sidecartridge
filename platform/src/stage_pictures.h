/* The two other pictures of the chord, in the flower's place on the Stage. Only stage.c uses this. */
#ifndef SC_STAGE_PICTURES_H
#define SC_STAGE_PICTURES_H

#include "stage_flower.h"

void stage_gate_draw(const painter *p, const stage_model *m, const stage_layout *l);
void stage_ledges_draw(const painter *p, const stage_model *m, const stage_layout *l);

#endif /* SC_STAGE_PICTURES_H */
