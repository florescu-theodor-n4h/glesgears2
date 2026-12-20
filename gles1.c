/*
 * OpenGL ES 1.x renderer: fixed-function lighting, client-side vertex
 * arrays and the built-in matrix stacks.  libGLESv1_CM.so.1 is opened at
 * run time.
 */
#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <stddef.h>

#include "gear.h"
#include "loader.h"
#include "render.h"

/*
 * GLES 1.1 ABI (GLES/gl.h, khrplatform.h): GLenum, GLbitfield and GLuint are
 * unsigned int; GLint and GLsizei are int; GLfloat is float.
 */
enum {
	GL_TRIANGLES = 0x0004,
	GL_DEPTH_BUFFER_BIT = 0x0100,
	GL_FRONT_AND_BACK = 0x0408,
	GL_LIGHTING = 0x0B50,
	GL_DEPTH_TEST = 0x0B71,
	GL_NORMALIZE = 0x0BA1,
	GL_POSITION = 0x1203,
	GL_FLOAT = 0x1406,
	GL_AMBIENT_AND_DIFFUSE = 0x1602,
	GL_MODELVIEW = 0x1700,
	GL_PROJECTION = 0x1701,
	GL_COLOR_BUFFER_BIT = 0x4000,
	GL_LIGHT0 = 0x4000,
	GL_VERTEX_ARRAY = 0x8074,
	GL_NORMAL_ARRAY = 0x8075
};

static void (*glViewport)(int x, int y, int width, int height);
static void (*glClearColor)(float red, float green, float blue, float alpha);
static void (*glClear)(unsigned int mask);
static void (*glEnable)(unsigned int capability);
static void (*glMatrixMode)(unsigned int mode);
static void (*glLoadIdentity)(void);
static void (*glFrustumf)(float left, float right, float bottom, float top,
	float near_plane, float far_plane);
static void (*glTranslatef)(float x, float y, float z);
static void (*glRotatef)(float degrees, float x, float y, float z);
static void (*glPushMatrix)(void);
static void (*glPopMatrix)(void);
static void (*glLightfv)(unsigned int light, unsigned int name, const float *values);
static void (*glMaterialfv)(unsigned int face, unsigned int name, const float *values);
static void (*glEnableClientState)(unsigned int array);
static void (*glVertexPointer)(int size, unsigned int type, int stride, const void *pointer);
static void (*glNormalPointer)(unsigned int type, int stride, const void *pointer);
static void (*glDrawArrays)(unsigned int mode, int first, int count);

static void *library;

int gles1_init(void)
{
	const struct symbol symbols[] = {
		{ "glViewport", &glViewport },
		{ "glClearColor", &glClearColor },
		{ "glClear", &glClear },
		{ "glEnable", &glEnable },
		{ "glMatrixMode", &glMatrixMode },
		{ "glLoadIdentity", &glLoadIdentity },
		{ "glFrustumf", &glFrustumf },
		{ "glTranslatef", &glTranslatef },
		{ "glRotatef", &glRotatef },
		{ "glPushMatrix", &glPushMatrix },
		{ "glPopMatrix", &glPopMatrix },
		{ "glLightfv", &glLightfv },
		{ "glMaterialfv", &glMaterialfv },
		{ "glEnableClientState", &glEnableClientState },
		{ "glVertexPointer", &glVertexPointer },
		{ "glNormalPointer", &glNormalPointer },
		{ "glDrawArrays", &glDrawArrays },
		{ NULL, NULL }
	};
	/* A directional light, fixed in eye space by the identity model-view. */
	const float light[4] = { 5.0f, 5.0f, 10.0f, 0.0f };

	library = load_library("libGLESv1_CM.so.1", symbols);
	if (!library)
		return 0;

	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_LIGHTING);
	glEnable(GL_LIGHT0);
	glEnable(GL_NORMALIZE);         /* the generated normals are not unit length */
	glLightfv(GL_LIGHT0, GL_POSITION, light);

	glEnableClientState(GL_VERTEX_ARRAY);
	glEnableClientState(GL_NORMAL_ARRAY);
	glVertexPointer(3, GL_FLOAT, sizeof(struct vertex), geometry.vertices->position);
	glNormalPointer(GL_FLOAT, sizeof(struct vertex), geometry.vertices->normal);
	return 1;
}

void gles1_draw(int width, int height, double angle)
{
	float aspect = (float)height / (float)width;
	int i;

	glViewport(0, 0, width, height);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glFrustumf(-1.0f, 1.0f, -aspect, aspect, 5.0f, 60.0f);

	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glTranslatef(0.0f, 0.0f, -40.0f);
	glRotatef(20.0f, 1.0f, 0.0f, 0.0f);
	glRotatef(30.0f, 0.0f, 1.0f, 0.0f);

	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	for (i = 0; i < geometry.gear_count; i++) {
		const struct gear *gear = &geometry.gears[i];

		glPushMatrix();
		glTranslatef(gear->x, gear->y, 0.0f);
		glRotatef((float)(gear->speed * angle + gear->phase), 0.0f, 0.0f, 1.0f);
		glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, gear->color);
		glDrawArrays(GL_TRIANGLES, gear->first, gear->count);
		glPopMatrix();
	}
}

void gles1_fini(void)
{
	if (library)
		dlclose(library);
	library = NULL;
}
