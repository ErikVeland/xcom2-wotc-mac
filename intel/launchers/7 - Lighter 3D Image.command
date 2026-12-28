#!/bin/zsh
# The fast Metal build with the 3D scene drawn at 75% of the width and height, then enlarged. This does change the picture.
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --hud --scale 75 --accel alloc,find,loc,read,prefetch,text,wait,overlap,metal,menu,trace,passes --name lighter
