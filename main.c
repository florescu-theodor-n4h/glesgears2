/*
 * gears: a minimal GLX-gears for Wayland, EGL and OpenGL ES 1.x / 2.0.
 *
 * Every Wayland, EGL and GLES entry point is resolved at run time with
 * dlopen()/dlsym(), so no development headers for those APIs are used.  The
 * few ABI types, constants and protocol tables that are needed are declared
 * here, each matching the layout of the corresponding C header.
 *
 * Target: ISO C99 plus POSIX.1-2008 (dlopen, readlink, clock_gettime).
 */
#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
 * Wayland client ABI (libwayland-client.so.0), from wayland-util.h and
 * wayland-client-core.h.  Every protocol object is an opaque struct wl_proxy;
 * the display is also a proxy (object id 1).  A request is sent with
 * wl_proxy_marshal_flags(): the opcode is the request's index within its
 * interface, and for a new_id argument the new object's interface and
 * version are passed and a NULL placeholder stands for the id itself.
 */
struct wl_display;
struct wl_proxy;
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

/* Request opcodes (index of the request in the protocol XML). */
enum {
	WL_DISPLAY_GET_REGISTRY = 1,
	WL_REGISTRY_BIND = 0,
	WL_COMPOSITOR_CREATE_SURFACE = 0,
	WL_SURFACE_DESTROY = 0,
	WL_SURFACE_COMMIT = 6,
	XDG_WM_BASE_DESTROY = 0,
	XDG_WM_BASE_GET_XDG_SURFACE = 2,
	XDG_WM_BASE_PONG = 3,
	XDG_SURFACE_DESTROY = 0,
	XDG_SURFACE_GET_TOPLEVEL = 1,
	XDG_SURFACE_ACK_CONFIGURE = 4,
	XDG_TOPLEVEL_DESTROY = 0,
	XDG_TOPLEVEL_SET_TITLE = 2
};

/* wl_proxy_marshal_flags() flag: destroy the proxy after sending. */
enum { WL_MARSHAL_FLAG_DESTROY = 1 };

/*
 * xdg-shell, version 1 subset, as wayland-scanner would generate it.
 * Requests are looked up by opcode, so every request up to the highest one
 * used must be listed; arguments of requests never sent have untyped (NULL)
 * interfaces.  Each event this client can receive at version 1 is listed and
 * no later events can arrive because version 1 is what gets bound.
 * Signature codes: u uint, i int, s string, o object, n new_id, a array,
 * ? nullable.
 */
static const struct wl_interface xdg_surface_interface;
static const struct wl_interface xdg_toplevel_interface;

static const struct wl_interface *untyped[3];
/* wl_surface is filled in after libwayland-client is loaded. */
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

/* Everything acquired so far; cleanup() releases whatever is non-null. */
static struct {
	void *wayland_library;
	struct wl_display *display;
	struct wl_proxy *registry;
	struct wl_proxy *compositor;
	struct wl_proxy *wm_base;
	struct wl_proxy *surface;
	struct wl_proxy *xdg_surface;
	struct wl_proxy *toplevel;
	int width, height;      /* current surface size */
	int configured;         /* first xdg_surface.configure acknowledged */
	int running;
} app;

/* Associates a symbol name with the address of the pointer it fills. */
struct symbol {
	const char *name;
	void *pointer;
};

/*
 * Opens a shared library and resolves a NULL-terminated symbol list.
 * ISO C has no conversion from dlsym()'s void * to a function pointer, but
 * POSIX requires them to share a representation, so the bytes are copied.
 */
static void *load_library(const char *file, const struct symbol *symbols)
{
	void *handle = dlopen(file, RTLD_NOW | RTLD_LOCAL);

	if (!handle) {
		fprintf(stderr, "gears: cannot load %s: %s\n", file, dlerror());
		return NULL;
	}
	for (; symbols->name; symbols++) {
		void *address = dlsym(handle, symbols->name);

		if (!address) {
			fprintf(stderr, "gears: %s: missing symbol %s\n", file, symbols->name);
			dlclose(handle);
			return NULL;
		}
		memcpy(symbols->pointer, &address, sizeof address);
	}
	return handle;
}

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
		{ NULL, NULL }
	};

	app.wayland_library = load_library("libwayland-client.so.0", symbols);
	get_xdg_surface_types[1] = wl_surface_interface;
	return app.wayland_library != NULL;
}

static int connect_wayland(void)
{
	app.display = wl_display_connect(NULL);
	if (!app.display) {
		fprintf(stderr, "gears: cannot connect to the Wayland display "
			"(is WAYLAND_DISPLAY set?)\n");
		return 0;
	}
	return 1;
}

/*
 * Sends a request; the first variadic argument is the marshal flags.  A new
 * object created by the request inherits the version of proxy.
 */
#define REQUEST(proxy, opcode, interface, ...) \
	wl_proxy_marshal_flags((proxy), (opcode), (interface), \
		wl_proxy_get_version(proxy), __VA_ARGS__)

static void handle_ping(void *data, struct wl_proxy *wm_base, uint32_t serial)
{
	REQUEST(wm_base, XDG_WM_BASE_PONG, NULL, 0, serial);
}

static const struct {
	void (*ping)(void *, struct wl_proxy *, uint32_t);
} wm_base_listener = { handle_ping };

/*
 * Only version 1 requests and events are used, so version 1 is bound; every
 * advertised global has version >= 1, so this never exceeds the advertised
 * version.
 */
static void handle_global(void *data, struct wl_proxy *registry, uint32_t name,
	const char *interface, uint32_t version)
{
	if (strcmp(interface, "wl_compositor") == 0 && !app.compositor) {
		app.compositor = wl_proxy_marshal_flags(registry, WL_REGISTRY_BIND,
			wl_compositor_interface, 1, 0,
			name, wl_compositor_interface->name, 1, NULL);
	} else if (strcmp(interface, "xdg_wm_base") == 0 && !app.wm_base) {
		app.wm_base = wl_proxy_marshal_flags(registry, WL_REGISTRY_BIND,
			&xdg_wm_base_interface, 1, 0,
			name, xdg_wm_base_interface.name, 1, NULL);
		if (app.wm_base)
			wl_proxy_add_listener(app.wm_base,
				(void (**)(void))&wm_base_listener, NULL);
	}
}

/* The globals used here are never removed by real compositors. */
static void handle_global_remove(void *data, struct wl_proxy *registry, uint32_t name)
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
static void handle_surface_configure(void *data, struct wl_proxy *xdg_surface,
	uint32_t serial)
{
	REQUEST(xdg_surface, XDG_SURFACE_ACK_CONFIGURE, NULL, 0, serial);
	app.configured = 1;
}

static const struct {
	void (*configure)(void *, struct wl_proxy *, uint32_t);
} xdg_surface_listener = { handle_surface_configure };

/* A zero width or height lets the client choose; keep the current size. */
static void handle_toplevel_configure(void *data, struct wl_proxy *toplevel,
	int32_t width, int32_t height, struct wl_array *states)
{
	if (width > 0 && height > 0) {
		app.width = width;
		app.height = height;
	}
}

static void handle_toplevel_close(void *data, struct wl_proxy *toplevel)
{
	app.running = 0;
}

static const struct {
	void (*configure)(void *, struct wl_proxy *, int32_t, int32_t, struct wl_array *);
	void (*close)(void *, struct wl_proxy *);
} toplevel_listener = { handle_toplevel_configure, handle_toplevel_close };

static int dispatch(void)
{
	if (wl_display_dispatch(app.display) < 0) {
		perror("gears: Wayland connection failed");
		return 0;
	}
	return 1;
}

/*
 * Binds the globals, creates the xdg_toplevel window and completes the
 * initial configure handshake: the role is assigned and committed without a
 * buffer, and no buffer may be attached before the first configure is
 * acknowledged.
 */
static int create_window(void)
{
	app.registry = REQUEST((struct wl_proxy *)app.display, WL_DISPLAY_GET_REGISTRY,
		wl_registry_interface, 0, NULL);
	if (!app.registry) {
		fprintf(stderr, "gears: cannot get the Wayland registry\n");
		return 0;
	}
	wl_proxy_add_listener(app.registry, (void (**)(void))&registry_listener, NULL);
	if (wl_display_roundtrip(app.display) < 0) {
		perror("gears: Wayland registry roundtrip failed");
		return 0;
	}
	if (!app.compositor || !app.wm_base) {
		fprintf(stderr, "gears: the compositor lacks %s\n",
			app.compositor ? "xdg_wm_base" : "wl_compositor");
		return 0;
	}

	app.surface = REQUEST(app.compositor, WL_COMPOSITOR_CREATE_SURFACE,
		wl_surface_interface, 0, NULL);
	if (!app.surface) {
		fprintf(stderr, "gears: cannot create a Wayland surface\n");
		return 0;
	}
	app.xdg_surface = REQUEST(app.wm_base, XDG_WM_BASE_GET_XDG_SURFACE,
		&xdg_surface_interface, 0, NULL, app.surface);
	if (!app.xdg_surface) {
		fprintf(stderr, "gears: cannot create an xdg_surface\n");
		return 0;
	}
	wl_proxy_add_listener(app.xdg_surface, (void (**)(void))&xdg_surface_listener, NULL);
	app.toplevel = REQUEST(app.xdg_surface, XDG_SURFACE_GET_TOPLEVEL,
		&xdg_toplevel_interface, 0, NULL);
	if (!app.toplevel) {
		fprintf(stderr, "gears: cannot create an xdg_toplevel\n");
		return 0;
	}
	wl_proxy_add_listener(app.toplevel, (void (**)(void))&toplevel_listener, NULL);
	REQUEST(app.toplevel, XDG_TOPLEVEL_SET_TITLE, NULL, 0, "gears");
	REQUEST(app.surface, WL_SURFACE_COMMIT, NULL, 0);

	app.width = 300;
	app.height = 300;
	app.running = 1;
	while (!app.configured && app.running)
		if (!dispatch())
			return 0;
	return app.running;
}

static void cleanup(void)
{
	if (app.toplevel)
		REQUEST(app.toplevel, XDG_TOPLEVEL_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (app.xdg_surface)
		REQUEST(app.xdg_surface, XDG_SURFACE_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (app.surface)
		REQUEST(app.surface, WL_SURFACE_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (app.wm_base)
		REQUEST(app.wm_base, XDG_WM_BASE_DESTROY, NULL, WL_MARSHAL_FLAG_DESTROY);
	if (app.compositor)
		wl_proxy_destroy(app.compositor);
	if (app.registry)
		wl_proxy_destroy(app.registry);
	if (app.display) {
		wl_display_roundtrip(app.display);  /* deliver the destructors */
		wl_display_disconnect(app.display);
	}
	if (app.wayland_library)
		dlclose(app.wayland_library);
}

static const char usage[] =
	"Usage: %s [OPTION]...\n"
	"Draw animated gears in a Wayland window with EGL and OpenGL ES.\n"
	"\n"
	"  --gles=VERSION, --gles VERSION  use OpenGL ES 1 or 2 (default 2)\n"
	"  -h, --help                      show this help and exit\n";

/* Returns the selected GLES version, 0 after --help, or -1 on error. */
static int parse_arguments(int argc, char **argv)
{
	int gles = 2;
	int i;

	for (i = 1; i < argc; i++) {
		const char *value;

		if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
			printf(usage, argv[0]);
			return 0;
		} else if (strncmp(argv[i], "--gles=", 7) == 0) {
			value = argv[i] + 7;
		} else if (strcmp(argv[i], "--gles") == 0) {
			if (++i == argc) {
				fprintf(stderr, "gears: option '--gles' requires a value (1 or 2)\n");
				return -1;
			}
			value = argv[i];
		} else {
			fprintf(stderr, "gears: unrecognized option '%s'\n"
				"Try '%s --help' for more information.\n", argv[i], argv[0]);
			return -1;
		}

		if (strcmp(value, "1") == 0) {
			gles = 1;
		} else if (strcmp(value, "2") == 0) {
			gles = 2;
		} else {
			fprintf(stderr, "gears: invalid GLES version '%s' (expected 1 or 2)\n", value);
			return -1;
		}
	}
	return gles;
}

int main(int argc, char **argv)
{
	int gles = parse_arguments(argc, argv);
	int ok;

	if (gles <= 0)
		return gles < 0;
	ok = load_wayland() && connect_wayland() && create_window();
	while (ok && app.running)
		ok = dispatch();
	cleanup();
	return !ok;
}
