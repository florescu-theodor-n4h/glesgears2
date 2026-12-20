#ifndef GEARS_EGL_H
#define GEARS_EGL_H

/*
 * Creates an OpenGL ES 1 or 2 context and a window surface for the
 * Wayland window, and makes them current.  Returns 0 after printing why.
 */
int egl_open(int gles);

/* Makes the next frame's buffer width x height. */
void egl_resize(int width, int height);

/* Presents the frame; also attaches, damages and commits the wl_surface. */
int egl_swap(void);

/* Releases whatever egl_open() acquired, even after a partial failure. */
void egl_close(void);

#endif
