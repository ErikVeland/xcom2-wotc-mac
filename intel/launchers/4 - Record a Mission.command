#!/bin/zsh
# The fast Metal build, also noting what the game was doing during every slow frame
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --hud --accel alloc,find,loc,read,prefetch,text,wait,overlap,metal,menu,trace,passes --name record
