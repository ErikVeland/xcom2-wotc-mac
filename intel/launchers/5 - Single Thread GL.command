#!/bin/zsh
# Turns off Apple's multithreaded OpenGL engine
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py single-thread-gl
