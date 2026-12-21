# gears

A minimal GLX-gears for native Wayland: three animated, lit gears drawn with
EGL and OpenGL ES 1.x or 2.0, in an `xdg_toplevel` window.

Every Wayland, EGL and GLES function is resolved at run time with
`dlopen()`/`dlsym()`. No Wayland, EGL, GL or X11 headers, no generated
protocol code and no helper libraries are used: the few ABI types, constants
and protocol tables needed are declared in the source.

## Dependencies

Build: a C99 compiler, POSIX.1-2008 headers, `make` and `libdl`.

Run time (shared libraries only, no development packages):

| Library                  | Used for                          |
|--------------------------|-----------------------------------|
| `libwayland-client.so.0` | Wayland connection and protocol   |
| `libwayland-egl.so.1`    | `wl_egl_window` for EGL           |
| `libEGL.so.1`            | EGL 1.5 (platform display/surface)|
| `libGLESv1_CM.so.1`      | only with `--gles=1`              |
| `libGLESv2.so.2`         | only with `--gles=2`              |

The compositor must offer `wl_compositor` and `xdg_wm_base` (version 1 of
each is bound). `zxdg_decoration_manager_v1` is used when present to request
a server-drawn title bar and borders. libwayland-client 1.20 or newer is
required (`wl_proxy_marshal_flags`).

## Build

    make            # builds ./gears
    make clean
    make CC=clang CFLAGS="-O2 -g" LDFLAGS=...

## Usage

    ./gears                 # OpenGL ES 2.0 (default)
    ./gears --gles=1        # OpenGL ES 1.x fixed function
    ./gears --gles 2
    ./gears --help

If the requested GLES version is unavailable the program fails with a
message; it never falls back to the other version. Close the window to quit.

## Resources

`gears` reads these files from the directory that contains the executable
(found through `/proc/self/exe`, or `argv[0]` where `/proc` is absent), so it
works from any current directory:

- `gear.vert`: gear geometry, used by both renderers.
- `v.glsl`, `f.glsl`: GLSL ES 1.00 vertex and fragment shaders, GLES 2 only.

### gear.vert format

Plain text, one gear per line, `#` comment lines and blank lines ignored:

    inner outer width teeth depth  red green blue  x y  speed phase

Radii, thickness and tooth depth of the classic glxgears gear, its RGB
color, the axis position, and its rotation `speed * angle + phase` in degrees.
Positions and normals of every triangle are generated from these numbers
with the glxgears construction. Storing parameters instead of about 2900
vertices keeps the file short and editable, at the cost of a ~100-line
generator (`gear.c`).

## Source layout

| File          | Purpose                                                |
|---------------|--------------------------------------------------------|
| `main.c`      | options, animation timing, frame loop                  |
| `loader.c`    | `dlopen()` + symbol table resolution                   |
| `resource.c`  | executable directory, whole-file loading               |
| `wayland.c`   | Wayland ABI, xdg-shell / xdg-decoration tables, window |
| `egl.c`       | EGL display, config, context, window surface           |
| `gear.c`      | `gear.vert` parsing, triangle generation, sine/cosine  |
| `gles1.c`     | GLES 1 renderer (fixed-function lighting)              |
| `gles2.c`     | GLES 2 renderer (shaders, own matrices)                |

Frames are paced by `wl_surface.frame` callbacks: a callback is requested
before every `eglSwapBuffers()`, and the next frame is drawn when it fires.
The animation angle comes from `CLOCK_MONOTONIC`, not the frame count.

## Known limitations

- Linux is the tested platform. On systems without `/proc/self/exe`, the
  program must be started with a path (`./gears`, not through `PATH`).
- No input handling. The window is closed through the compositor.
- When the compositor stops sending frame callbacks (hidden window), drawing
  stops, and a pending resize is applied on the next frame.
- Without xdg-decoration support some compositors draw no title bar, so the
  window cannot be moved or resized interactively.
- On the development board (PowerVR, Mesa), the default `zink` driver
  aborts in the vendor Vulkan library. Use the native driver:

      MESA_LOADER_DRIVER_OVERRIDE=es_drm ./gears
