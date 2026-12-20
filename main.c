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
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

/*
 * Wayland EGL window ABI (libwayland-egl.so.1, wayland-egl-core.h): wraps a
 * wl_surface as the native window handed to EGL.
 */
struct wl_egl_window;

static struct wl_egl_window *(*wl_egl_window_create)(struct wl_proxy *surface,
	int width, int height);
static void (*wl_egl_window_destroy)(struct wl_egl_window *window);

/*
 * EGL 1.5 ABI (libEGL.so.1, egl.h, eglplatform.h, khrplatform.h).  EGLDisplay,
 * EGLConfig, EGLContext and EGLSurface are opaque pointers (void * here, with
 * EGL_NO_* being NULL); EGLint is int32_t; EGLBoolean and EGLenum are
 * unsigned int; EGLAttrib is intptr_t.  The platform variants of display and
 * surface creation are used because their native types are plain pointers.
 */
enum {
	EGL_BLUE_SIZE = 0x3022,
	EGL_GREEN_SIZE = 0x3023,
	EGL_RED_SIZE = 0x3024,
	EGL_DEPTH_SIZE = 0x3025,
	EGL_SURFACE_TYPE = 0x3033,
	EGL_NONE = 0x3038,
	EGL_RENDERABLE_TYPE = 0x3040,
	EGL_CONTEXT_CLIENT_VERSION = 0x3098,
	EGL_OPENGL_ES_API = 0x30A0,
	EGL_PLATFORM_WAYLAND_KHR = 0x31D8,
	EGL_WINDOW_BIT = 0x0004,
	EGL_OPENGL_ES_BIT = 0x0001,     /* EGL_RENDERABLE_TYPE: GLES 1.x */
	EGL_OPENGL_ES2_BIT = 0x0004     /* EGL_RENDERABLE_TYPE: GLES 2.0 */
};

static void *(*eglGetPlatformDisplay)(unsigned int platform, void *native_display,
	const intptr_t *attributes);
static unsigned int (*eglInitialize)(void *display, int32_t *major, int32_t *minor);
static unsigned int (*eglBindAPI)(unsigned int api);
static unsigned int (*eglChooseConfig)(void *display, const int32_t *attributes,
	void **configs, int32_t size, int32_t *count);
static void *(*eglCreateContext)(void *display, void *config, void *share,
	const int32_t *attributes);
static void *(*eglCreatePlatformWindowSurface)(void *display, void *config,
	void *native_window, const intptr_t *attributes);
static unsigned int (*eglMakeCurrent)(void *display, void *draw, void *read,
	void *context);
static unsigned int (*eglSwapBuffers)(void *display, void *surface);
static unsigned int (*eglDestroySurface)(void *display, void *surface);
static unsigned int (*eglDestroyContext)(void *display, void *context);
static unsigned int (*eglTerminate)(void *display);
static int32_t (*eglGetError)(void);

/* Everything acquired so far; cleanup() releases whatever is non-null. */
static struct {
	char *directory;        /* executable's directory, ending in '/' */
	void *wayland_library;
	void *wayland_egl_library;
	void *egl_library;
	struct wl_display *display;
	struct wl_proxy *registry;
	struct wl_proxy *compositor;
	struct wl_proxy *wm_base;
	struct wl_proxy *surface;
	struct wl_proxy *xdg_surface;
	struct wl_proxy *toplevel;
	struct wl_egl_window *native_window;
	void *egl_display;
	void *egl_context;
	void *egl_surface;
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

/*
 * Finds the directory holding the executable, so resources are found
 * whatever the current directory is.  On Linux /proc/self/exe names the
 * executable itself; elsewhere argv[0] is used when it contains a '/'
 * (relative names stay valid because the process never changes directory).
 * readlink() does not terminate the result and truncates silently, so the
 * buffer grows until the link fits with room for the terminator.
 */
static char *executable_directory(const char *argv0)
{
	char *path = NULL;
	size_t size = 256;

	for (;;) {
		char *bigger = realloc(path, size);
		ssize_t length;

		if (!bigger) {
			free(path);
			fprintf(stderr, "gears: out of memory\n");
			return NULL;
		}
		path = bigger;
		length = readlink("/proc/self/exe", path, size);
		if (length < 0) {
			free(path);
			path = NULL;
			break;
		}
		if ((size_t)length < size) {
			path[length] = '\0';
			break;
		}
		if (size > SIZE_MAX / 2) {
			free(path);
			path = NULL;
			break;
		}
		size *= 2;
	}

	if (!path || !strchr(path, '/')) {
		free(path);
		if (!argv0 || !strchr(argv0, '/')) {
			fprintf(stderr, "gears: cannot determine the executable's directory\n");
			return NULL;
		}
		path = strdup(argv0);
		if (!path) {
			fprintf(stderr, "gears: out of memory\n");
			return NULL;
		}
	}
	strrchr(path, '/')[1] = '\0';
	return path;
}

/*
 * Reads a whole file from the executable's directory into a NUL-terminated
 * buffer, retrying interrupted reads and continuing after short ones.
 */
static char *load_resource(const char *name)
{
	size_t directory_length = strlen(app.directory);
	size_t name_length = strlen(name);
	size_t used = 0, size = 4096;
	char *path, *text = NULL;
	int fd;

	if (name_length >= SIZE_MAX - directory_length ||
	    !(path = malloc(directory_length + name_length + 1))) {
		fprintf(stderr, "gears: out of memory\n");
		return NULL;
	}
	memcpy(path, app.directory, directory_length);
	memcpy(path + directory_length, name, name_length + 1);

	fd = open(path, O_RDONLY);
	if (fd < 0) {
		fprintf(stderr, "gears: cannot open %s: %s\n", path, strerror(errno));
		free(path);
		return NULL;
	}
	for (;;) {
		ssize_t count;

		if (!text || used == size - 1) {
			char *bigger = NULL;

			if (text)
				size = size <= SIZE_MAX / 2 ? size * 2 : 0;
			if (size)
				bigger = realloc(text, size);
			if (!bigger) {
				fprintf(stderr, "gears: out of memory reading %s\n", path);
				break;
			}
			text = bigger;
		}
		count = read(fd, text + used, size - 1 - used);
		if (count < 0 && errno == EINTR)
			continue;
		if (count < 0) {
			fprintf(stderr, "gears: cannot read %s: %s\n", path, strerror(errno));
			break;
		}
		if (count == 0) {
			text[used] = '\0';
			close(fd);
			free(path);
			return text;
		}
		used += (size_t)count;
	}
	close(fd);
	free(path);
	free(text);
	return NULL;
}

static int load_geometry(void)
{
	char *text = load_resource("gear.vert");

	if (!text)
		return 0;
	free(text);
	return 1;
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

static int load_egl(void)
{
	const struct symbol window_symbols[] = {
		{ "wl_egl_window_create", &wl_egl_window_create },
		{ "wl_egl_window_destroy", &wl_egl_window_destroy },
		{ NULL, NULL }
	};
	const struct symbol egl_symbols[] = {
		{ "eglGetPlatformDisplay", &eglGetPlatformDisplay },
		{ "eglInitialize", &eglInitialize },
		{ "eglBindAPI", &eglBindAPI },
		{ "eglChooseConfig", &eglChooseConfig },
		{ "eglCreateContext", &eglCreateContext },
		{ "eglCreatePlatformWindowSurface", &eglCreatePlatformWindowSurface },
		{ "eglMakeCurrent", &eglMakeCurrent },
		{ "eglSwapBuffers", &eglSwapBuffers },
		{ "eglDestroySurface", &eglDestroySurface },
		{ "eglDestroyContext", &eglDestroyContext },
		{ "eglTerminate", &eglTerminate },
		{ "eglGetError", &eglGetError },
		{ NULL, NULL }
	};

	app.wayland_egl_library = load_library("libwayland-egl.so.1", window_symbols);
	if (!app.wayland_egl_library)
		return 0;
	app.egl_library = load_library("libEGL.so.1", egl_symbols);
	return app.egl_library != NULL;
}

static int egl_failed(const char *call)
{
	fprintf(stderr, "gears: %s failed (EGL error 0x%04x)\n", call,
		(unsigned int)eglGetError());
	return 0;
}

/*
 * The GLES API is bound and a config with the matching renderable type is
 * chosen before the context is created; a missing GLES version is an error,
 * never a reason to fall back to the other one.
 */
static int create_egl(int gles)
{
	const int32_t config_attributes[] = {
		EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
		EGL_RENDERABLE_TYPE, gles == 1 ? EGL_OPENGL_ES_BIT : EGL_OPENGL_ES2_BIT,
		EGL_RED_SIZE, 1,
		EGL_GREEN_SIZE, 1,
		EGL_BLUE_SIZE, 1,
		EGL_DEPTH_SIZE, 1,
		EGL_NONE
	};
	const int32_t context_attributes[] = {
		EGL_CONTEXT_CLIENT_VERSION, gles,
		EGL_NONE
	};
	void *config;
	int32_t count;

	app.egl_display = eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, app.display, NULL);
	if (!app.egl_display)
		return egl_failed("eglGetPlatformDisplay");
	if (!eglInitialize(app.egl_display, NULL, NULL))
		return egl_failed("eglInitialize");
	if (!eglBindAPI(EGL_OPENGL_ES_API))
		return egl_failed("eglBindAPI");
	if (!eglChooseConfig(app.egl_display, config_attributes, &config, 1, &count))
		return egl_failed("eglChooseConfig");
	if (count < 1) {
		fprintf(stderr, "gears: no EGL config supports OpenGL ES %d windows\n", gles);
		return 0;
	}
	app.egl_context = eglCreateContext(app.egl_display, config, NULL, context_attributes);
	if (!app.egl_context) {
		fprintf(stderr, "gears: OpenGL ES %d is not available\n", gles);
		return egl_failed("eglCreateContext");
	}

	app.native_window = wl_egl_window_create(app.surface, app.width, app.height);
	if (!app.native_window) {
		fprintf(stderr, "gears: cannot create the Wayland EGL window\n");
		return 0;
	}
	app.egl_surface = eglCreatePlatformWindowSurface(app.egl_display, config,
		app.native_window, NULL);
	if (!app.egl_surface)
		return egl_failed("eglCreatePlatformWindowSurface");
	if (!eglMakeCurrent(app.egl_display, app.egl_surface, app.egl_surface, app.egl_context))
		return egl_failed("eglMakeCurrent");
	return 1;
}

/* eglSwapBuffers() attaches the new buffer, damages and commits the surface. */
static int redraw(void)
{
	if (!eglSwapBuffers(app.egl_display, app.egl_surface))
		return egl_failed("eglSwapBuffers");
	return 1;
}

static void cleanup(void)
{
	if (app.egl_display) {
		eglMakeCurrent(app.egl_display, NULL, NULL, NULL);
		if (app.egl_surface)
			eglDestroySurface(app.egl_display, app.egl_surface);
		if (app.egl_context)
			eglDestroyContext(app.egl_display, app.egl_context);
		eglTerminate(app.egl_display);
	}
	if (app.native_window)
		wl_egl_window_destroy(app.native_window);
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
	if (app.egl_library)
		dlclose(app.egl_library);
	if (app.wayland_egl_library)
		dlclose(app.wayland_egl_library);
	if (app.wayland_library)
		dlclose(app.wayland_library);
	free(app.directory);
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
	app.directory = executable_directory(argv[0]);
	ok = app.directory && load_geometry() && load_wayland() && load_egl() && connect_wayland() && create_window()
		&& create_egl(gles) && redraw();
	while (ok && app.running)
		ok = dispatch();
	cleanup();
	return !ok;
}
