#!/bin/zsh
# The fast Metal build with regular stack samples, to find what slows loading and missions
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --hud --record --accel alloc,find,loc,read,metal --name record
