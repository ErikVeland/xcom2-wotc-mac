#!/bin/zsh
# The fast Metal build, also saving the Metal source of every shader for the native port. Reach the menu, then quit
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --hud --accel alloc,find,loc,read,text,wait,metal,shaders --name shaders
