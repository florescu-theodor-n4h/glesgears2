# Only the dynamic loader library is linked; Wayland, EGL and GLES are
# opened at run time with dlopen(), so no development packages are needed.
CFLAGS = -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes \
         -Wmissing-prototypes -Wno-unused-parameter
LDFLAGS =
LDLIBS = -ldl

gears: main.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ main.c $(LDLIBS)

clean:
	rm -f gears

.PHONY: clean
