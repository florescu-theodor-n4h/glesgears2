// GLSL ES 1.00 fragment shader: output the interpolated lit color.
precision mediump float;

varying vec4 shade;

void main()
{
	gl_FragColor = shade;
}
