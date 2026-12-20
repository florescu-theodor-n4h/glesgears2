# Gear geometry for gears (shared by the GLES 1 and GLES 2 renderers).
#
# One gear per line; '#' starts a comment line, blank lines are ignored.
# Numbers are separated by blanks, decimal point is '.'.
#
#   inner outer width teeth depth   red green blue   x y   speed phase
#
#   inner, outer  radius of the hole and of the pitch circle
#   width         thickness along z
#   teeth         number of teeth (integer, at least 1)
#   depth         tooth depth (radial)
#   red..blue     color, 0..1
#   x, y          position of the gear axis in the scene
#   speed, phase  rotation in degrees: speed * angle + phase
#
# Every vertex position and normal is generated from these numbers with the
# classic glxgears construction; color applies to the whole gear.

1.0 4.0 1.0 20 0.7   0.8 0.1 0.0   -3.0 -2.0    1.0   0.0
0.5 2.0 2.0 10 0.7   0.0 0.8 0.2    3.1 -2.0   -2.0  -9.0
1.3 2.0 0.5 10 0.7   0.2 0.2 1.0   -3.1  4.2   -2.0 -25.0
