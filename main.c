/*
 * gears: a minimal GLX-gears for Wayland, EGL and OpenGL ES 1.x / 2.0.
 *
 * Every Wayland, EGL and GLES entry point is resolved at run time with
 * dlopen()/dlsym(), so no development headers for those APIs are used.  The
 * few ABI types, constants and protocol tables needed are declared in the
 * module that uses them, each matching the layout of the C header it
 * replaces.
 *
 * Target: ISO C99 plus POSIX.1-2008 (dlopen, readlink, clock_gettime).
 */
#include <stdio.h>
#include <string.h>

#include "egl.h"
#include "gear.h"
#include "render.h"
#include "resource.h"
#include "wayland.h"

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

static int gles;

static int draw(void)
{
	if (gles == 1)
		gles1_draw(window.width, window.height, 0.0);
	else
		gles2_draw(window.width, window.height, 0.0);
	return egl_swap();
}

int main(int argc, char **argv)
{
	int ok;

	gles = parse_arguments(argc, argv);
	if (gles <= 0)
		return gles < 0;
	ok = resource_init(argv[0]) && geometry_load() && window_open("gears")
		&& egl_open(gles) && (gles == 1 ? gles1_init() : gles2_init()) && draw();
	while (ok && window.running)
		ok = window_dispatch();
	gles1_fini();
	gles2_fini();
	egl_close();
	window_close();
	geometry_free();
	resource_fini();
	return !ok;
}
