/*
 * Gear geometry: gear.vert holds a few numbers per gear (see that file) and
 * the triangles are generated here with the classic glxgears construction.
 * Storing parameters instead of thousands of vertices keeps the file
 * readable and editable; the cost is this small generator.
 */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gear.h"
#include "resource.h"

/* Per tooth: 3 quads on each face, 4 outer side quads, 2 inner quads. */
enum { VERTICES_PER_TOOTH = (3 * 2 + 4 + 2) * 6 };

struct geometry geometry;

/* Range reduction to [-90, 90] degrees, then a Taylor polynomial (error < 4e-6). */
double sine(double degrees)
{
	double x = degrees - 360.0 * (long)(degrees / 360.0);
	double r, r2;

	if (x > 180.0)
		x -= 360.0;
	else if (x < -180.0)
		x += 360.0;
	if (x > 90.0)
		x = 180.0 - x;
	else if (x < -90.0)
		x = -180.0 - x;
	r = x * (3.14159265358979323846 / 180.0);
	r2 = r * r;
	return r * (1 - r2 / 6 * (1 - r2 / 20 * (1 - r2 / 42 * (1 - r2 / 72 * (1 - r2 / 110)))));
}

double cosine(double degrees)
{
	return sine(degrees + 90.0);
}

static void polar(float point[2], float radius, double degrees)
{
	point[0] = radius * (float)cosine(degrees);
	point[1] = radius * (float)sine(degrees);
}

static struct vertex *emit(struct vertex *v, const float point[2], float z,
	float nx, float ny, float nz)
{
	v->position[0] = point[0];
	v->position[1] = point[1];
	v->position[2] = z;
	v->normal[0] = nx;
	v->normal[1] = ny;
	v->normal[2] = nz;
	return v + 1;
}

/* Quad a b c d in the plane z, facing nz (+1 front, -1 back). */
static struct vertex *face(struct vertex *v, const float *a, const float *b,
	const float *c, const float *d, float z, float nz)
{
	v = emit(v, a, z, 0, 0, nz);
	v = emit(v, b, z, 0, 0, nz);
	v = emit(v, c, z, 0, 0, nz);
	v = emit(v, a, z, 0, 0, nz);
	v = emit(v, c, z, 0, 0, nz);
	return emit(v, d, z, 0, 0, nz);
}

/* Edge a-b extruded from z to -z; na and nb are the xy normals at a and b. */
static struct vertex *side(struct vertex *v, const float *a, const float *b,
	float z, const float *na, const float *nb)
{
	v = emit(v, a, z, na[0], na[1], 0);
	v = emit(v, b, z, nb[0], nb[1], 0);
	v = emit(v, b, -z, nb[0], nb[1], 0);
	v = emit(v, a, z, na[0], na[1], 0);
	v = emit(v, b, -z, nb[0], nb[1], 0);
	return emit(v, a, -z, na[0], na[1], 0);
}

/*
 * Each tooth spans 4 * da degrees: it rises from the root circle r1 to the
 * tip circle r2 and back over 3 * da, followed by a gap of da on r1.  The
 * faces join the outline to the hole of radius r0.
 */
static struct vertex *generate(struct vertex *v, float inner, float outer,
	float width, int teeth, float depth)
{
	float r0 = inner, r1 = outer - depth / 2, r2 = outer + depth / 2;
	float z = width / 2;
	double da = 90.0 / teeth;
	int i, k;

	for (i = 0; i < teeth; i++) {
		double angle = i * 360.0 / teeth;
		float outline[5][2], hole[3][2], inward[3][2], normal[2];
		int s;

		polar(outline[0], r1, angle);
		polar(outline[1], r2, angle + da);
		polar(outline[2], r2, angle + 2 * da);
		polar(outline[3], r1, angle + 3 * da);
		polar(outline[4], r1, angle + 4 * da);
		polar(hole[0], r0, angle);
		polar(hole[1], r0, angle + 3 * da);
		polar(hole[2], r0, angle + 4 * da);

		for (s = -1; s <= 1; s += 2) {
			v = face(v, hole[0], outline[0], outline[3], hole[1], s * z, (float)s);
			v = face(v, hole[1], outline[3], outline[4], hole[2], s * z, (float)s);
			v = face(v, outline[0], outline[1], outline[2], outline[3], s * z, (float)s);
		}
		for (k = 0; k < 4; k++) {
			normal[0] = outline[k + 1][1] - outline[k][1];
			normal[1] = outline[k][0] - outline[k + 1][0];
			v = side(v, outline[k], outline[k + 1], z, normal, normal);
		}
		for (k = 0; k < 3; k++) {
			inward[k][0] = -hole[k][0];
			inward[k][1] = -hole[k][1];
		}
		for (k = 0; k < 2; k++)
			v = side(v, hole[k], hole[k + 1], z, inward[k], inward[k + 1]);
	}
	return v;
}

/* Validates one gear line and appends its gear and triangles. */
static int add_gear(const char *line, int number)
{
	struct gear gear = { { 0, 0, 0, 1 }, 0, 0, 0, 0, 0, 0 };
	float inner, outer, width, depth;
	int teeth, used = 0, total;
	struct gear *gears;
	struct vertex *vertices;

	if (sscanf(line, "%f %f %f %d %f %f %f %f %f %f %f %f %n",
		   &inner, &outer, &width, &teeth, &depth,
		   &gear.color[0], &gear.color[1], &gear.color[2],
		   &gear.x, &gear.y, &gear.speed, &gear.phase, &used) != 12
	    || line[used] != '\0' || teeth < 1 || teeth > 1000
	    || !(inner >= 0 && depth > 0 && width > 0 && inner < outer - depth / 2)) {
		fprintf(stderr, "gears: gear.vert:%d: invalid gear definition\n", number);
		return 0;
	}

	total = geometry.gear_count
		? geometry.gears[geometry.gear_count - 1].first
		  + geometry.gears[geometry.gear_count - 1].count
		: 0;
	gear.first = total;
	gear.count = teeth * VERTICES_PER_TOOTH;
	if (gear.count > INT_MAX - total || geometry.gear_count == INT_MAX
	    || (size_t)(total + gear.count) > SIZE_MAX / sizeof *vertices) {
		fprintf(stderr, "gears: gear.vert:%d: too many vertices\n", number);
		return 0;
	}
	gears = realloc(geometry.gears, (size_t)(geometry.gear_count + 1) * sizeof *gears);
	if (!gears) {
		fprintf(stderr, "gears: out of memory\n");
		return 0;
	}
	geometry.gears = gears;
	vertices = realloc(geometry.vertices, (size_t)(total + gear.count) * sizeof *vertices);
	if (!vertices) {
		fprintf(stderr, "gears: out of memory\n");
		return 0;
	}
	geometry.vertices = vertices;
	generate(vertices + total, inner, outer, width, teeth, depth);
	geometry.gears[geometry.gear_count++] = gear;
	return 1;
}

int geometry_load(void)
{
	char *text = resource_load("gear.vert");
	char *line, *next;
	int number = 0;

	if (!text)
		return 0;
	for (line = text; line; line = next) {
		next = strchr(line, '\n');
		if (next)
			*next++ = '\0';
		number++;
		line += strspn(line, " \t\r");
		if (*line == '\0' || *line == '#')
			continue;
		if (!add_gear(line, number)) {
			free(text);
			return 0;
		}
	}
	free(text);
	if (geometry.gear_count == 0) {
		fprintf(stderr, "gears: gear.vert defines no gears\n");
		return 0;
	}
	return 1;
}

void geometry_free(void)
{
	free(geometry.vertices);
	free(geometry.gears);
	geometry.vertices = NULL;
	geometry.gears = NULL;
	geometry.gear_count = 0;
}
