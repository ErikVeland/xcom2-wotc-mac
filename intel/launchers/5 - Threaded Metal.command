#!/bin/zsh
# The fast Metal build with Feral's multi-threaded Metal encoding turned on
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal-threaded --hud --accel alloc,find,loc,read,prefetch,text,wait,overlap,metal,menu --name threaded
