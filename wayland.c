/*
 * Wayland client side: minimal client ABI, xdg-shell metadata and the
 * window life cycle.  libwayland-client.so.0 is opened at run time.
 */
#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "loader.h"
#include "wayland.h"

/*
 * Client ABI from wayland-util.h and wayland-client-core.h.  Every protocol
 * object is an opaque struct wl_proxy; the display is also a proxy (object
 * id 1).  A request is sent with wl_proxy_marshal_flags(): the opcode is the
 * request's index in its interface, and for a new_id argument the new
 * object's interface and version are passed and NULL stands for the id.
 */
struct wl_array;

struct wl_message {
	const char *name;
	const char *signature;                /* argument type codes */
	const struct wl_interface **types;    /* interface of each argument */
};

struct wl_interface {
	const char *name;
	int version;
	int method_count;
	const struct wl_message *methods;     /* requests, indexed by opcode */
	int event_count;
	const struct wl_message *events;      /* events, indexed by opcode */
};

static struct wl_display *(*wl_display_connect)(const char *name);
static void (*wl_display_disconnect)(struct wl_display *display);
static int (*wl_display_dispatch)(struct wl_display *display);
static int (*wl_display_roundtrip)(struct wl_display *display);
static struct wl_proxy *(*wl_proxy_marshal_flags)(struct wl_proxy *proxy,
	uint32_t opcode, const struct wl_interface *interface, uint32_t version,
	uint32_t flags, ...);
static int (*wl_proxy_add_listener)(struct wl_proxy *proxy,
	void (**implementation)(void), void *data);
static uint32_t (*wl_proxy_get_version)(struct wl_proxy *proxy);
static void (*wl_proxy_destroy)(struct wl_proxy *proxy);

/* Core interface descriptions exported as data by libwayland-client. */
static const struct wl_interface *wl_registry_interface;
static const struct wl_interface *wl_compositor_interface;
static const struct wl_interface *wl_surface_interface;
static const struct wl_interface *wl_callback_interface;

/* Request opcodes (index of the request in the protocol XML). */
enum {
	WL_DISPLAY_GET_REGISTRY = 1,
	WL_REGISTRY_BIND = 0,
	WL_COMPOSITOR_CREATE_SURFACE = 0,
	WL_SURFACE_DESTROY = 0,
	WL_SURFACE_FRAME = 3,
	WL_SURFACE_COMMIT = 6,
	XDG_WM_BASE_DESTROY = 0,
	XDG_WM_BASE_GET_XDG_SURFACE = 2,
	XDG_WM_BASE_PONG = 3,
	XDG_SURFACE_DESTROY = 0,
	XDG_SURFACE_GET_TOPLEVEL = 1,
	XDG_SURFACE_ACK_CONFIGURE = 4,
	XDG_TOPLEVEL_DESTROY = 0,
	XDG_TOPLEVEL_SET_TITLE = 2,
	DECORATION_MANAGER_DESTROY = 0,
	DECORATION_MANAGER_GET_TOPLEVEL_DECORATION = 1,
	TOPLEVEL_DECORATION_DESTROY = 0,
	TOPLEVEL_DECORATION_SET_MODE = 1
};

/* wl_proxy_marshal_flags() flag: destroy the proxy after sending. */
enum { WL_MARSHAL_FLAG_DESTROY = 1 };

/*
 * xdg-shell, version 1 subset, as wayland-scanner would generate it.
 * Requests are looked up by opcode, so every request up to the highest one
 * used is listed; arguments of requests never sent are left untyped (NULL).
 * All events of version 1 are listed, and no later event can arrive because
 * version 1 is what gets bound.  Signature codes: u uint, i int, s string,
 * o object, n new_id, a array, ? nullable.
 */
static const struct wl_interface xdg_surface_interface;
static const struct wl_interface xdg_toplevel_interface;

static const struct wl_interface *untyped[3];
/* The wl_surface entry is filled in once libwayland-client is loaded. */
static const struct wl_interface *get_xdg_surface_types[2] = { &xdg_surface_interface };
static const struct wl_interface *get_toplevel_types[1] = { &xdg_toplevel_interface };

static const struct wl_message xdg_wm_base_requests[] = {
	{ "destroy", "", untyped },
	{ "create_positioner", "n", untyped },
	{ "get_xdg_surface", "no", get_xdg_surface_types },
	{ "pong", "u", untyped }
};
static const struct wl_message xdg_wm_base_events[] = {
	{ "ping", "u", untyped }
};
static const struct wl_message xdg_surface_requests[] = {
	{ "destroy", "", untyped },
	{ "get_toplevel", "n", get_toplevel_types },
	{ "get_popup", "n?oo", untyped },
	{ "set_window_geometry", "iiii", untyped },
	{ "ack_configure", "u", untyped }
};
static const struct wl_message xdg_surface_events[] = {
	{ "configure", "u", untyped }
};
static const struct wl_message xdg_toplevel_requests[] = {
	{ "destroy", "", untyped },
	{ "set_parent", "?o", untyped },
	{ "set_title", "s", untyped }
};
static const struct wl_message xdg_toplevel_events[] = {
	{ "configure", "iia", untyped },
	{ "close", "", untyped }
};

static const struct wl_interface xdg_wm_base_interface = {
	"xdg_wm_base", 1, 4, xdg_wm_base_requests, 1, xdg_wm_base_events
};
static const struct wl_interface xdg_surface_interface = {
	"xdg_surface", 1, 5, xdg_surface_requests, 1, xdg_surface_events
};
static const struct wl_interface xdg_toplevel_interface = {
	"xdg_toplevel", 1, 3, xdg_toplevel_requests, 2, xdg_toplevel_events
};

/*
 * xdg-decoration-unstable-v1, version 1, optional: asks the compositor to
 * draw the title bar and borders, without which some compositors give the
 * window no way to be moved or resized.  The configure event that reports
 * the chosen mode has no listener; libwayland drops it, as the window looks
 * the same in either mode.
 */
enum { TOPLEVEL_DECORATION_MODE_SERVER_SIDE = 2 };

static const struct wl_interface toplevel_decoration_interface;

static const struct wl_interface *get_toplevel_decoration_types[2] = {
	&toplevel_decoration_interface, &xdg_toplevel_interface
};

static const struct wl_message decoration_manager_requests[] = {
	{ "destroy", "", untyped },
	{ "get_toplevel_decoration", "no", get_toplevel_decoration_types }
};
static const struct wl_message toplevel_decoration_requests[] = {
	{ "destroy", "", untyped },
	{ "set_mode", "u", untyped }
};
static const struct wl_message toplevel_decoration_events[] = {
	{ "configure", "u", untyped }
};

static const struct wl_interface decoration_manager_interface = {
	"zxdg_decoration_manager_v1", 1, 2, decoration_manager_requests, 0, NULL
};
static const struct wl_interface toplevel_decoration_interface = {
	"zxdg_toplevel_decoration_v1", 1, 2, toplevel_decoration_requests,
	1, toplevel_decoration_events
};

/*
 * Sends a request; the first variadic argument is the marshal flags.  A new
 * object created by the request inherits the version of proxy.
 */
#define REQUEST(proxy, opcode, interface, ...) \
	wl_proxy_marshal_flags((proxy), (opcode), (interface), \
		wl_proxy_get_version(proxy), __VA_ARGS__)

struct window window;

static void *library;
static struct wl_proxy *registry;
static struct wl_proxy *compositor;
static struct wl_proxy *wm_base;
static struct wl_proxy *xdg_surface;
static struct wl_proxy *toplevel;
static struct wl_proxy *decoration_manager;
static struct wl_proxy *decoration;
static struct wl_proxy *frame;  /* pending wl_surface.frame callback */
static void (*frame_done)(void);
static int configured;          /* first xdg_surface.configure acknowledged */

static void handle_ping(void *data, struct wl_proxy *proxy, uint32_t serial)
{
	REQUEST(proxy, XDG_WM_BASE_PONG, NULL, 0, serial);
}

static const struct {
	void (*ping)(void *, struct wl_proxy *, uint32_t);
} wm_base_listener = { handle_ping };

/*
 * Only version 1 requests and events are used, so version 1 is bound; every
 * advertised global has version >= 1, so this never exceeds the advertised
 * version.
 */
static void handle_global(void *data, struct wl_proxy *proxy, uint32_t name,
	const char *interface, uint32_t version)
{
	if (strcmp(interface, "wl_compositor") == 0 && !compositor) {
		compositor = wl_proxy_marshal_flags(proxy, WL_REGISTRY_BIND,
			wl_compositor_interface, 1, 0,
			name, wl_compositor_interface->name, 1, NULL);
	} else if (strcmp(interface, "xdg_wm_base") == 0 && !wm_base) {
		wm_base = wl_proxy_marshal_flags(proxy, WL_REGISTRY_BIND,
			&xdg_wm_base_interface, 1, 0,
			name, xdg_wm_base_interface.name, 1, NULL);
		if (wm_base)
			wl_proxy_add_listener(wm_base, (void (**)(void))&wm_base_listener, NULL);
	} else if (strcmp(interface, "zxdg_decoration_manager_v1") == 0 && !decoration_manager) {
		decoration_manager = wl_proxy_marshal_flags(proxy, WL_REGISTRY_BIND,
			&decoration_manager_interface, 1, 0,
			name, decoration_manager_interface.name, 1, NULL);
	}
}

/* The globals used here are never removed by real compositors. */
static void handle_global_remove(void *data, struct wl_proxy *proxy, uint32_t name)
{
}

static const struct {
	void (*global)(void *, struct wl_proxy *, uint32_t, const char *, uint32_t);
	void (*global_remove)(void *, struct wl_proxy *, uint32_t);
} registry_listener = { handle_global, handle_global_remove };

/*
 * Every xdg_surface.configure must be acknowledged; the new state takes
 * effect with the next wl_surface.commit.
 */
static void handle_surface_configure(void *data, struct wl_proxy *proxy, uint32_t serial)
{
	REQUEST(proxy, XDG_SURFACE_ACK_CONFIGURE, NULL, 0, serial);
	configured = 1;
}

static const struct {
	void (*configure)(void *, struct wl_proxy *, uint32_t);
} xdg_surface_listener = { handle_surface_configure };

/* A zero width or height lets the client choose; keep the current size. */
static void handle_toplevel_configure(void *data, struct wl_proxy *proxy,
	int32_t width, int32_t height, struct wl_array *states)
{
	if (width > 0 && height > 0) {
		window.width = width;
		window.height = height;
	}
}

static void handle_toplevel_close(void *data, struct wl_proxy *proxy)
{
	window.running = 0;
}

static const struct {
	void (*configure)(void *, struct wl_proxy *, int32_t, int32_t, struct wl_array *);
	void (*close)(void *, struct wl_proxy *);
} toplevel_listener = { handle_toplevel_configure, handle_toplevel_close };

static int load_wayland(void)
{
	const struct symbol symbols[] = {
		{ "wl_display_connect", &wl_display_connect },
		{ "wl_display_disconnect", &wl_display_disconnect },
		{ "wl_display_dispatch", &wl_display_dispatch },
		{ "wl_display_roundtrip", &wl_display_roundtrip },
		{ "wl_proxy_marshal_flags", &wl_proxy_marshal_flags },
		{ "wl_proxy_add_listener", &wl_proxy_add_listener },
		{ "wl_proxy_get_version", &wl_proxy_get_version },
		{ "wl_proxy_destroy", &wl_proxy_destroy },
		{ "wl_registry_interface", &wl_registry_interface },
		{ "wl_compositor_interface", &wl_compositor_interface },
		{ "wl_surface_interface", &wl_surface_interface },
		{ "wl_callback_interface", &wl_callback_interface },
		{ NULL, NULL }
	};

	library = load_library("libwayland-client.so.0", symbols);
	if (!library)
		return 0;
	get_xdg_surface_types[1] = wl_surface_interface;
	return 1;
}

static int bind_globals(void)
{
	registry = REQUEST((struct wl_proxy *)window.display, WL_DISPLAY_GET_REGISTRY,
		wl_registry_interface, 0, NULL);
	if (!registry) {
		fprintf(stderr, "gears: cannot get the Wayland registry\n");
		return 0;
	}
	wl_proxy_add_listener(registry, (void (**)(void))&registry_listener, NULL);
	if (wl_display_roundtrip(window.display) < 0) {
		perror("gears: Wayland registry roundtrip failed");
		return 0;
	}
	if (!compositor || !wm_base) {
		fprintf(stderr, "gears: the compositor lacks %s\n",
			compositor ? "xdg_wm_base" : "wl_compositor");
		return 0;
	}
	return 1;
}

/*
 * The role is assigned and committed without a buffer; no buffer may be
 * attached before the first configure has been acknowledged.
 */
static int create_toplevel(const char *title)
{
	window.surface = REQUEST(compositor, WL_COMPOSITOR_CREATE_SURFACE,
		wl_surface_interface, 0, NULL);
	if (!window.surface) {
		fprintf(stderr, "gears: cannot create a Wayland surface\n");
		return 0;
	}
	xdg_surface = REQUEST(wm_base, XDG_WM_BASE_GET_XDG_SURFACE,
		&xdg_surface_interface, 0, NULL, window.surface);
	if (!xdg_surface) {
		fprintf(stderr, "gears: cannot create an xdg_surface\n");
		return 0;
	}
	wl_proxy_add_listener(xdg_surface, (void (**)(void))&xdg_surface_listener, NULL);
	toplevel = REQUEST(xdg_surface, XDG_SURFACE_GET_TOPLEVEL,
		&xdg_toplevel_interface, 0, NULL);
	if (!toplevel) {
		fprintf(stderr, "gears: cannot create an xdg_toplevel\n");
		return 0;
	}
	wl_proxy_add_listener(toplevel, (void (**)(void))&toplevel_listener, NULL);
	REQUEST(toplevel, XDG_TOPLEVEL_SET_TITLE, NULL, 0, title);
	/* Must precede the initial commit, so the first configure honors it. */
	if (decoration_manager) {
		decoration = REQUEST(decoration_manager,
			DECORATION_MANAGER_GET_TOPLEVEL_DECORATION,
			&toplevel_decoration_interface, 0, NULL, toplevel);
		if (decoration)
			REQUEST(decoration, TOPLEVEL_DECORATION_SET_MODE, NULL, 0,
				TOPLEVEL_DECORATION_MODE_SERVER_SIDE);
	}
	REQUEST(window.surface, WL_SURFACE_COMMIT, NULL, 0);

	window.width = 300;
	window.height = 300;
	window.running = 1;
	while (!configured && window.running)
		if (!window_dispatch())
			return 0;
	return window.running;
}

int window_open(const char *title)
{
	if (!load_wayland())
		return 0;
	window.display = wl_display_connect(NULL);
	if (!window.display) {
		fprintf(stderr, "gears: cannot connect to the Wayland display "
			"(is WAYLAND_DISPLAY set?)\n");
		return 0;
	}
	return bind_globals() && create_toplevel(title);
}

int window_dispatch(void)
{
	if (wl_display_dispatch(window.display) < 0) {
		perror("gears: Wayland connection failed");
		return 0;
	}
	return 1;
}

/* wl_callback.done is a destructor event: the proxy is destroyed here. */
static void handle_frame_done(void *data, struct wl_proxy *proxy, uint32_t time)
{
	wl_proxy_destroy(proxy);
	frame = NULL;
	frame_done();
}

static const struct {
	void (*done)(void *, struct wl_proxy *, uint32_t);
} frame_listener = { handle_frame_done };

/*
 * The request only takes effect with the next wl_surface.commit, which
 * eglSwapBuffers() performs.
 */
int window_request_frame(void (*done)(void))
{
	frame = REQUEST(window.surface, WL_SURFACE_FRAME, wl_callback_interface, 0, NULL);
	if (!frame) {
		fprintf(stderr, "gears: cannot request a frame callback\n");
		return 0;
	}
	frame_done = done;
	wl_proxy_add_listener(frame, (void (**)(void))&frame_listener, NULL);
	return 1;
}

void window_close(void)
{
	if (frame)
		wl_proxy_destroy(frame);
	if (decoration)         /* before its toplevel, or it is orphaned */
		REQUEST(decoration, TOPLEVEL_DECORATION_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (toplevel)
		REQUEST(toplevel, XDG_TOPLEVEL_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (xdg_surface)
		REQUEST(xdg_surface, XDG_SURFACE_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (window.surface)
		REQUEST(window.surface, WL_SURFACE_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (decoration_manager)
		REQUEST(decoration_manager, DECORATION_MANAGER_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (wm_base)
		REQUEST(wm_base, XDG_WM_BASE_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (compositor)
		wl_proxy_destroy(compositor);
	if (registry)
		wl_proxy_destroy(registry);
	if (window.display) {
		wl_display_roundtrip(window.display);   /* deliver the destructors */
		wl_display_disconnect(window.display);
	}
	if (library)
		dlclose(library);
}
