/* The Stage without a window, a sound card or a clock, for looking at and measuring every style on every
 * chip: stills and runs of frames as files (tools/stills makes sheets and moving pictures of them), and
 * what a frame costs. Started with --stills and --stage-cost. */
#ifndef SC_STAGE_STILLS_H
#define SC_STAGE_STILLS_H

/* Which: a comma-separated list of styles; empty: every style with a flower of its own, and soul. Files
 * are STYLE-CHIP-MOMENT.bmp in dir, which must be there. frames: this many more of each as a run, 40 ms
 * apart, STYLE-CHIP-fNNN.bmp. Returns 0 when all went well. */
int stage_stills(const char *dir, const char *which, int w, int h, int frames);
/* Prints one line per style and chip: time to draw a frame, and how much is in it. The renderer is the
 * graphics card's, without waiting for the screen; needs SDL's video. */
int stage_cost(const char *which, int w, int h, int as);

#endif /* SC_STAGE_STILLS_H */
