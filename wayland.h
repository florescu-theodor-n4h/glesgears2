#ifndef GEARS_WAYLAND_H
#define GEARS_WAYLAND_H

/* Opaque libwayland-client objects. */
struct wl_display;
struct wl_proxy;

/* The xdg_toplevel window; read-only outside wayland.c. */
struct window {
	struct wl_display *display;
	struct wl_proxy *surface;       /* the wl_surface */
	int width, height;              /* size requested by the compositor */
	int running;                    /* cleared when the window is closed */
};

extern struct window window;

/*
 * Loads libwayland-client, connects, creates the window and waits for its
 * first configure.  Returns 0 after printing why it failed.
 */
int window_open(const char *title);

/* Blocks until events arrive and handles them; 0 if the connection failed. */
int window_dispatch(void);

/*
 * Asks for done() to be called from window_dispatch() when the compositor
 * is ready for a new frame; at most one request may be pending.
 */
int window_request_frame(void (*done)(void));

/* Releases whatever window_open() acquired, even after a partial failure. */
void window_close(void);

#endif
