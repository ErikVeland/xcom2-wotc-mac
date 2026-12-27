#!/bin/zsh
# Loading screens warm only pipelines that took 20 ms or more
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py shader-filter
