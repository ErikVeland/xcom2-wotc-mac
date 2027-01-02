#!/bin/zsh
# Every load-time fix plus Feral's built-in Metal renderer, with Apple's performance HUD
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --hud --accel alloc,find,loc,read,prefetch,text,wait,overlap,metal,menu --name fast-metal
