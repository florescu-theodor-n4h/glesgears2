#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "resource.h"

static char *directory;         /* executable's directory, ending in '/' */

/*
 * Finds the directory that holds the executable, so resources are found from
 * any current directory.  On Linux /proc/self/exe names the executable
 * itself; elsewhere argv[0] is used when it contains a '/' (a relative name
 * stays valid because the process never changes directory).  readlink()
 * neither terminates nor reports truncation, so the buffer grows until the
 * link fits with room for the terminator.
 */
int resource_init(const char *argv0)
{
	char *path = NULL;
	size_t size = 256;

	for (;;) {
		char *bigger = realloc(path, size);
		ssize_t length;

		if (!bigger) {
			free(path);
			fprintf(stderr, "gears: out of memory\n");
			return 0;
		}
		path = bigger;
		length = readlink("/proc/self/exe", path, size);
		if (length >= 0 && (size_t)length < size) {
			path[length] = '\0';
			break;
		}
		if (length < 0 || size > SIZE_MAX / 2) {
			free(path);
			path = NULL;
			break;
		}
		size *= 2;
	}

	if (!path || !strchr(path, '/')) {
		free(path);
		if (!argv0 || !strchr(argv0, '/')) {
			fprintf(stderr, "gears: cannot determine the executable's directory\n");
			return 0;
		}
		path = strdup(argv0);
		if (!path) {
			fprintf(stderr, "gears: out of memory\n");
			return 0;
		}
	}
	strrchr(path, '/')[1] = '\0';
	directory = path;
	return 1;
}

/* Interrupted reads are retried and short reads continued until end of file. */
char *resource_load(const char *name)
{
	size_t directory_length = strlen(directory);
	size_t name_length = strlen(name);
	size_t used = 0, size = 4096;
	char *path, *text = NULL;
	int fd;

	if (name_length >= SIZE_MAX - directory_length ||
	    !(path = malloc(directory_length + name_length + 1))) {
		fprintf(stderr, "gears: out of memory\n");
		return NULL;
	}
	memcpy(path, directory, directory_length);
	memcpy(path + directory_length, name, name_length + 1);

	fd = open(path, O_RDONLY);
	if (fd < 0) {
		fprintf(stderr, "gears: cannot open %s: %s\n", path, strerror(errno));
		free(path);
		return NULL;
	}
	for (;;) {
		ssize_t count;

		if (!text || used == size - 1) {
			char *bigger = NULL;

			if (text)
				size = size <= SIZE_MAX / 2 ? size * 2 : 0;
			if (size)
				bigger = realloc(text, size);
			if (!bigger) {
				fprintf(stderr, "gears: out of memory reading %s\n", path);
				break;
			}
			text = bigger;
		}
		count = read(fd, text + used, size - 1 - used);
		if (count < 0 && errno == EINTR)
			continue;
		if (count < 0) {
			fprintf(stderr, "gears: cannot read %s: %s\n", path, strerror(errno));
			break;
		}
		if (count == 0) {
			text[used] = '\0';
			close(fd);
			free(path);
			return text;
		}
		used += (size_t)count;
	}
	close(fd);
	free(path);
	free(text);
	return NULL;
}

void resource_fini(void)
{
	free(directory);
	directory = NULL;
}
