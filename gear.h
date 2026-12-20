#ifndef GEARS_GEAR_H
#define GEARS_GEAR_H

/* Interleaved vertex shared by both renderers; normals are not unit length. */
struct vertex {
	float position[3];
	float normal[3];
};

/* One gear: a range of triangles in the shared vertex array. */
struct gear {
	float color[4];         /* RGBA */
	float x, y;             /* axis position in the scene */
	float speed, phase;     /* rotation in degrees: speed * angle + phase */
	int first, count;       /* vertex range for glDrawArrays(GL_TRIANGLES) */
};

struct geometry {
	struct vertex *vertices;
	struct gear *gears;
	int gear_count;
};

extern struct geometry geometry;

/* Parses gear.vert and generates the triangles; 0 after printing why not. */
int geometry_load(void);

void geometry_free(void);

/* Sine and cosine of an angle in degrees, without linking libm. */
double sine(double degrees);
double cosine(double degrees);

#endif
