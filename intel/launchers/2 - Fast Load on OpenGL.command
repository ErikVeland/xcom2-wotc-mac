#!/bin/zsh
# Every load-time fix on the renderer the game normally uses
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py control --accel alloc,find,loc,read,text,wait --name fast-gl
