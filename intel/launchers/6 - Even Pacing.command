#!/bin/zsh
# The fast Metal build held to an even 30 frames per second, to compare how smooth it feels
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --hud --fps 30 --accel alloc,find,loc,read,prefetch,text,wait,overlap,metal,menu --name even-pace
