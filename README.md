# gears

Minimal GLX-gears for native Wayland, using EGL and OpenGL ES 1.x or 2.0.

All Wayland, EGL and GLES libraries are opened at run time with `dlopen()`;
building needs only a C99 compiler, POSIX headers and `libdl`.

## Build

    make
    make clean

## Plan

1. Skeleton, Makefile, command line (`--gles=1|2`, `--help`).
2. Dynamic loading and minimal Wayland client ABI definitions.
3. Registry discovery and xdg-shell initialization.
4. EGL initialization and Wayland EGL window surface.
5. Resource loading from the executable's directory.
6. Gear geometry (`gear.vert`) parsing and generation.
7. GLES 1 fixed-function renderer.
8. GLES 2 renderer with `v.glsl` and `f.glsl`.
9. Animation driven by frame callbacks, resize, cleanup.
10. Tests and documentation.
