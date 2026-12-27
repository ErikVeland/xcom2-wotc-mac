#!/bin/zsh
# Same build and settings, no change
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py control
