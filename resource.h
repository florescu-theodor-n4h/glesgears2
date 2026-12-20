#ifndef GEARS_RESOURCE_H
#define GEARS_RESOURCE_H

/* Locates the executable's directory; returns 0 after printing why not. */
int resource_init(const char *argv0);

/*
 * Returns the NUL-terminated contents of a file beside the executable, to be
 * released with free(), or NULL after printing why.
 */
char *resource_load(const char *name);

void resource_fini(void);

#endif
