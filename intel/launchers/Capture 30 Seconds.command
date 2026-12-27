#!/bin/zsh
# Attach Instruments to the running trial
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py --capture
