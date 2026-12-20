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
 * Wayland client ABI (libwayland-client.so.0).  Every protocol object is an
 * opaque struct wl_proxy; the display is the proxy for object id 1.
 */
struct wl_display;

static struct wl_display *(*wl_display_connect)(const char *name);
static void (*wl_display_disconnect)(struct wl_display *display);

/* Everything acquired so far; cleanup() releases whatever is non-null. */
static struct {
	void *wayland_library;
	struct wl_display *display;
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
		{ NULL, NULL }
	};

	app.wayland_library = load_library("libwayland-client.so.0", symbols);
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

static void cleanup(void)
{
	if (app.display)
		wl_display_disconnect(app.display);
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
	ok = load_wayland() && connect_wayland();
	cleanup();
	return !ok;
}
