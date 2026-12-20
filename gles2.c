/*
 * OpenGL ES 2.0 renderer: v.glsl and f.glsl loaded at run time, client-side
 * vertex attribute arrays and matrices computed here.  libGLESv2.so.2 is
 * opened at run time.
 */
#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gear.h"
#include "loader.h"
#include "render.h"
#include "resource.h"

/*
 * GLES 2.0 ABI (GLES2/gl2.h, khrplatform.h): GLenum, GLbitfield and GLuint
 * are unsigned int; GLint and GLsizei are int; GLboolean is unsigned char;
 * GLfloat is float; GLchar is char.
 */
enum {
	GL_FALSE = 0,
	GL_TRIANGLES = 0x0004,
	GL_DEPTH_BUFFER_BIT = 0x0100,
	GL_DEPTH_TEST = 0x0B71,
	GL_FLOAT = 0x1406,
	GL_COLOR_BUFFER_BIT = 0x4000,
	GL_FRAGMENT_SHADER = 0x8B30,
	GL_VERTEX_SHADER = 0x8B31,
	GL_COMPILE_STATUS = 0x8B81,
	GL_LINK_STATUS = 0x8B82,
	GL_INFO_LOG_LENGTH = 0x8B84
};

static void (*glViewport)(int x, int y, int width, int height);
static void (*glClearColor)(float red, float green, float blue, float alpha);
static void (*glClear)(unsigned int mask);
static void (*glEnable)(unsigned int capability);
static void (*glDrawArrays)(unsigned int mode, int first, int count);
static unsigned int (*glCreateShader)(unsigned int type);
static void (*glShaderSource)(unsigned int shader, int count,
	const char *const *strings, const int *lengths);
static void (*glCompileShader)(unsigned int shader);
static void (*glGetShaderiv)(unsigned int shader, unsigned int name, int *value);
static void (*glGetShaderInfoLog)(unsigned int shader, int size, int *length, char *log);
static void (*glDeleteShader)(unsigned int shader);
static unsigned int (*glCreateProgram)(void);
static void (*glAttachShader)(unsigned int program, unsigned int shader);
static void (*glLinkProgram)(unsigned int program);
static void (*glGetProgramiv)(unsigned int program, unsigned int name, int *value);
static void (*glGetProgramInfoLog)(unsigned int program, int size, int *length, char *log);
static void (*glDeleteProgram)(unsigned int program);
static void (*glUseProgram)(unsigned int program);
static int (*glGetAttribLocation)(unsigned int program, const char *name);
static int (*glGetUniformLocation)(unsigned int program, const char *name);
static void (*glEnableVertexAttribArray)(unsigned int index);
static void (*glVertexAttribPointer)(unsigned int index, int size, unsigned int type,
	unsigned char normalized, int stride, const void *pointer);
static void (*glUniformMatrix4fv)(int location, int count, unsigned char transpose,
	const float *values);
static void (*glUniform4fv)(int location, int count, const float *values);

static void *library;
static unsigned int program;
static int modelview_location, projection_location, color_location;

/* Column-major 4x4 matrices, as glUniformMatrix4fv() expects; m = m * b. */
static void multiply(float m[16], const float b[16])
{
	float product[16];
	int column, row, k;

	for (column = 0; column < 4; column++)
		for (row = 0; row < 4; row++) {
			product[column * 4 + row] = 0.0f;
			for (k = 0; k < 4; k++)
				product[column * 4 + row] += m[k * 4 + row] * b[column * 4 + k];
		}
	memcpy(m, product, sizeof product);
}

static void translate(float m[16], float x, float y, float z)
{
	const float translation[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1 };

	multiply(m, translation);
}

/* Rotation about the x (0), y (1) or z (2) axis. */
static void rotate(float m[16], double degrees, int axis)
{
	float rotation[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	int i = (axis + 1) % 3, j = (axis + 2) % 3;
	float c = (float)cosine(degrees), s = (float)sine(degrees);

	rotation[i * 4 + i] = c;
	rotation[j * 4 + j] = c;
	rotation[i * 4 + j] = s;
	rotation[j * 4 + i] = -s;
	multiply(m, rotation);
}

/* Prints the info log of a shader or program, using the matching getters. */
static void print_log(unsigned int object, const char *subject, const char *what,
	void (*get)(unsigned int, unsigned int, int *),
	void (*get_log)(unsigned int, int, int *, char *))
{
	int length = 0;
	char *log;

	get(object, GL_INFO_LOG_LENGTH, &length);
	log = length > 0 ? malloc((size_t)length) : NULL;
	if (log)
		get_log(object, length, NULL, log);
	fprintf(stderr, "gears: %s: %s failed%s%s\n", subject, what,
		log ? ":\n" : "", log ? log : "");
	free(log);
}

static unsigned int compile(unsigned int type, const char *file)
{
	char *source = resource_load(file);
	unsigned int shader;
	int status = 0;

	if (!source)
		return 0;
	shader = glCreateShader(type);
	if (!shader) {
		fprintf(stderr, "gears: glCreateShader failed for %s\n", file);
		free(source);
		return 0;
	}
	glShaderSource(shader, 1, (const char *const *)&source, NULL);
	glCompileShader(shader);
	free(source);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
	if (!status) {
		print_log(shader, file, "compilation", glGetShaderiv, glGetShaderInfoLog);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

/* The shaders are only flagged for deletion while attached to the program. */
static int link_program(void)
{
	unsigned int vertex_shader, fragment_shader;
	int status = 0;

	vertex_shader = compile(GL_VERTEX_SHADER, "v.glsl");
	if (!vertex_shader)
		return 0;
	fragment_shader = compile(GL_FRAGMENT_SHADER, "f.glsl");
	if (!fragment_shader) {
		glDeleteShader(vertex_shader);
		return 0;
	}
	program = glCreateProgram();
	if (program) {
		glAttachShader(program, vertex_shader);
		glAttachShader(program, fragment_shader);
		glLinkProgram(program);
		glGetProgramiv(program, GL_LINK_STATUS, &status);
	}
	glDeleteShader(vertex_shader);
	glDeleteShader(fragment_shader);
	if (!program) {
		fprintf(stderr, "gears: glCreateProgram failed\n");
		return 0;
	}
	if (!status) {
		print_log(program, "v.glsl + f.glsl", "linking", glGetProgramiv, glGetProgramInfoLog);
		return 0;
	}
	return 1;
}

static int find_attribute(const char *name)
{
	int location = glGetAttribLocation(program, name);

	if (location < 0)
		fprintf(stderr, "gears: v.glsl has no active attribute '%s'\n", name);
	return location;
}

static int find_uniform(const char *name)
{
	int location = glGetUniformLocation(program, name);

	if (location < 0)
		fprintf(stderr, "gears: shaders have no active uniform '%s'\n", name);
	return location;
}

int gles2_init(void)
{
	const struct symbol symbols[] = {
		{ "glViewport", &glViewport },
		{ "glClearColor", &glClearColor },
		{ "glClear", &glClear },
		{ "glEnable", &glEnable },
		{ "glDrawArrays", &glDrawArrays },
		{ "glCreateShader", &glCreateShader },
		{ "glShaderSource", &glShaderSource },
		{ "glCompileShader", &glCompileShader },
		{ "glGetShaderiv", &glGetShaderiv },
		{ "glGetShaderInfoLog", &glGetShaderInfoLog },
		{ "glDeleteShader", &glDeleteShader },
		{ "glCreateProgram", &glCreateProgram },
		{ "glAttachShader", &glAttachShader },
		{ "glLinkProgram", &glLinkProgram },
		{ "glGetProgramiv", &glGetProgramiv },
		{ "glGetProgramInfoLog", &glGetProgramInfoLog },
		{ "glDeleteProgram", &glDeleteProgram },
		{ "glUseProgram", &glUseProgram },
		{ "glGetAttribLocation", &glGetAttribLocation },
		{ "glGetUniformLocation", &glGetUniformLocation },
		{ "glEnableVertexAttribArray", &glEnableVertexAttribArray },
		{ "glVertexAttribPointer", &glVertexAttribPointer },
		{ "glUniformMatrix4fv", &glUniformMatrix4fv },
		{ "glUniform4fv", &glUniform4fv },
		{ NULL, NULL }
	};
	int position, normal;

	library = load_library("libGLESv2.so.2", symbols);
	if (!library || !link_program())
		return 0;
	position = find_attribute("position");
	normal = find_attribute("normal");
	modelview_location = find_uniform("modelview");
	projection_location = find_uniform("projection");
	color_location = find_uniform("color");
	if (position < 0 || normal < 0 || modelview_location < 0
	    || projection_location < 0 || color_location < 0)
		return 0;

	glUseProgram(program);
	glEnableVertexAttribArray((unsigned int)position);
	glEnableVertexAttribArray((unsigned int)normal);
	glVertexAttribPointer((unsigned int)position, 3, GL_FLOAT, GL_FALSE,
		sizeof(struct vertex), geometry.vertices->position);
	glVertexAttribPointer((unsigned int)normal, 3, GL_FLOAT, GL_FALSE,
		sizeof(struct vertex), geometry.vertices->normal);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glEnable(GL_DEPTH_TEST);
	return 1;
}

/* Same scene as the GLES 1 renderer: frustum, view and per-gear transform. */
void gles2_draw(int width, int height, double angle)
{
	const float near_plane = 5.0f, far_plane = 60.0f;
	float projection[16] = { 0 };
	float view[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	int i;

	projection[0] = near_plane;
	projection[5] = near_plane * (float)width / (float)height;
	projection[10] = -(far_plane + near_plane) / (far_plane - near_plane);
	projection[11] = -1.0f;
	projection[14] = -2.0f * far_plane * near_plane / (far_plane - near_plane);
	translate(view, 0.0f, 0.0f, -40.0f);
	rotate(view, 20.0, 0);
	rotate(view, 30.0, 1);

	glViewport(0, 0, width, height);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glUniformMatrix4fv(projection_location, 1, GL_FALSE, projection);
	for (i = 0; i < geometry.gear_count; i++) {
		const struct gear *gear = &geometry.gears[i];
		float modelview[16];

		memcpy(modelview, view, sizeof view);
		translate(modelview, gear->x, gear->y, 0.0f);
		rotate(modelview, gear->speed * angle + gear->phase, 2);
		glUniformMatrix4fv(modelview_location, 1, GL_FALSE, modelview);
		glUniform4fv(color_location, 1, gear->color);
		glDrawArrays(GL_TRIANGLES, gear->first, gear->count);
	}
}

void gles2_fini(void)
{
	if (program)
		glDeleteProgram(program);
	program = 0;
	if (library)
		dlclose(library);
	library = NULL;
}
