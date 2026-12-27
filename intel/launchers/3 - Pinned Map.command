#!/bin/zsh
# Removes the AMD workaround carried over from an older Mac
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py pinned-map
