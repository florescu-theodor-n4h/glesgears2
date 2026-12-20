// GLSL ES 1.00 vertex shader: per-vertex diffuse lighting of one gear.
attribute vec3 position;
attribute vec3 normal;

uniform mat4 modelview;
uniform mat4 projection;
uniform vec4 color;

varying vec4 shade;

void main()
{
	// Directional light fixed in eye space, as in glxgears.
	vec3 light = normalize(vec3(5.0, 5.0, 10.0));
	// The model-view has no scaling, so it also transforms the normals.
	vec3 n = normalize((modelview * vec4(normal, 0.0)).xyz);
	float diffuse = max(dot(n, light), 0.0);

	shade = vec4(color.rgb * (0.2 + 0.8 * diffuse), color.a);
	gl_Position = projection * modelview * vec4(position, 1.0);
}
