/*
 * EGL on Wayland: libwayland-egl.so.1 and libEGL.so.1 are opened at run time.
 */
#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

#include "egl.h"
#include "loader.h"
#include "wayland.h"

/*
 * Wayland EGL window ABI (wayland-egl-core.h): wraps a wl_surface as the
 * native window handed to EGL.
 */
struct wl_egl_window;

static struct wl_egl_window *(*wl_egl_window_create)(struct wl_proxy *surface,
	int width, int height);
static void (*wl_egl_window_destroy)(struct wl_egl_window *window);
static void (*wl_egl_window_resize)(struct wl_egl_window *window,
	int width, int height, int dx, int dy);

/*
 * EGL 1.5 ABI (egl.h, eglplatform.h, khrplatform.h).  EGLDisplay, EGLConfig,
 * EGLContext and EGLSurface are opaque pointers (void * here, EGL_NO_* being
 * NULL); EGLint is int32_t; EGLBoolean and EGLenum are unsigned int;
 * EGLAttrib is intptr_t.  The platform variants of display and surface
 * creation are used because their native handles are plain pointers.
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

static void *window_library;
static void *egl_library;
static struct wl_egl_window *native_window;
static int native_width, native_height;
static void *display;
static void *context;
static void *surface;

static int load_egl(void)
{
	const struct symbol window_symbols[] = {
		{ "wl_egl_window_create", &wl_egl_window_create },
		{ "wl_egl_window_destroy", &wl_egl_window_destroy },
		{ "wl_egl_window_resize", &wl_egl_window_resize },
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

	window_library = load_library("libwayland-egl.so.1", window_symbols);
	if (!window_library)
		return 0;
	egl_library = load_library("libEGL.so.1", egl_symbols);
	return egl_library != NULL;
}

static int egl_failed(const char *call)
{
	fprintf(stderr, "gears: %s failed (EGL error 0x%04x)\n", call,
		(unsigned int)eglGetError());
	return 0;
}

/*
 * The GLES API is bound and a config with the matching renderable type is
 * chosen before the context is created.  A missing GLES version is an
 * error, never a reason to fall back to the other one.
 */
int egl_open(int gles)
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

	if (!load_egl())
		return 0;
	display = eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, window.display, NULL);
	if (!display)
		return egl_failed("eglGetPlatformDisplay");
	if (!eglInitialize(display, NULL, NULL))
		return egl_failed("eglInitialize");
	if (!eglBindAPI(EGL_OPENGL_ES_API))
		return egl_failed("eglBindAPI");
	if (!eglChooseConfig(display, config_attributes, &config, 1, &count))
		return egl_failed("eglChooseConfig");
	if (count < 1) {
		fprintf(stderr, "gears: no EGL config supports OpenGL ES %d windows\n", gles);
		return 0;
	}
	context = eglCreateContext(display, config, NULL, context_attributes);
	if (!context) {
		fprintf(stderr, "gears: OpenGL ES %d is not available\n", gles);
		return egl_failed("eglCreateContext");
	}

	native_width = window.width;
	native_height = window.height;
	native_window = wl_egl_window_create(window.surface, native_width, native_height);
	if (!native_window) {
		fprintf(stderr, "gears: cannot create the Wayland EGL window\n");
		return 0;
	}
	surface = eglCreatePlatformWindowSurface(display, config, native_window, NULL);
	if (!surface)
		return egl_failed("eglCreatePlatformWindowSurface");
	if (!eglMakeCurrent(display, surface, surface, context))
		return egl_failed("eglMakeCurrent");
	return 1;
}

/* The new size applies to the next buffer, i.e. after the next swap. */
void egl_resize(int width, int height)
{
	if (width == native_width && height == native_height)
		return;
	wl_egl_window_resize(native_window, width, height, 0, 0);
	native_width = width;
	native_height = height;
}

int egl_swap(void)
{
	if (!eglSwapBuffers(display, surface))
		return egl_failed("eglSwapBuffers");
	return 1;
}

/* The EGL surface goes before the wl_egl_window, which goes before the wl_surface. */
void egl_close(void)
{
	if (display) {
		eglMakeCurrent(display, NULL, NULL, NULL);
		if (surface)
			eglDestroySurface(display, surface);
		if (context)
			eglDestroyContext(display, context);
		eglTerminate(display);
	}
	if (native_window)
		wl_egl_window_destroy(native_window);
	if (egl_library)
		dlclose(egl_library);
	if (window_library)
		dlclose(window_library);
}
