# Only the dynamic loader library is linked; Wayland, EGL and GLES are
# opened at run time with dlopen(), so no development packages are needed.
CFLAGS = -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes \
         -Wmissing-prototypes -Wno-unused-parameter
LDFLAGS =
LDLIBS = -ldl

OBJECTS = main.o loader.o resource.o wayland.o egl.o gear.o gles1.o gles2.o
HEADERS = loader.h resource.h wayland.h egl.h gear.h render.h

gears: $(OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

$(OBJECTS): $(HEADERS)

clean:
	rm -f gears $(OBJECTS)

.PHONY: clean
