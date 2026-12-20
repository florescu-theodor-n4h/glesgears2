#ifndef GEARS_RENDER_H
#define GEARS_RENDER_H

/*
 * The two independent renderers.  init() loads the GLES library and sets up
 * state for the current context; draw() renders one frame of the shared
 * geometry with the gear angle in degrees; fini() releases what init() got.
 */
int gles1_init(void);
void gles1_draw(int width, int height, double angle);
void gles1_fini(void);

int gles2_init(void);
void gles2_draw(int width, int height, double angle);
void gles2_fini(void);

#endif
