#!/bin/zsh
# Feral's built-in Metal renderer, with Apple's performance HUD
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py metal --hud
