#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "loader.h"

/*
 * ISO C has no conversion from dlsym()'s void * to a function pointer, but
 * POSIX requires them to share a representation, so the bytes are copied.
 */
void *load_library(const char *file, const struct symbol *symbols)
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
