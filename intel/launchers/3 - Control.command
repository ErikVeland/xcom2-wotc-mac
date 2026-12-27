#!/bin/zsh
# Unchanged control build, with timings recorded
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py control --accel watch
