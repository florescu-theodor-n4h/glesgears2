#ifndef GEARS_LOADER_H
#define GEARS_LOADER_H

/* Associates a symbol name with the address of the pointer it fills. */
struct symbol {
	const char *name;
	void *pointer;
};

/*
 * Opens a shared library and resolves a list of symbols ending with a NULL
 * name.  Returns the handle for dlclose(), or NULL after printing why.
 */
void *load_library(const char *file, const struct symbol *symbols);

#endif
