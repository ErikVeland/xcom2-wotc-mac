#!/bin/zsh
# Play in a lasting copy of the game. Progress is kept there, and saves are backed up before every start
cd -- "$(dirname -- "$0")" || exit 1
/usr/bin/python3 -u -B ./source/pref_trial.py --play
