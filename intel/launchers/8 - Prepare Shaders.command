#!/bin/zsh
# Builds every known shader once, so that macOS remembers them. Stay at the main menu until it says that it is done.
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --every-shader --accel alloc,find,loc,read,prefetch,text,wait,metal,menu --name shaders
