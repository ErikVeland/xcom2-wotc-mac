#!/bin/sh
# Builds the viewer next to its sources, or runs the battle checks with "test". Needs Xcode 26 or later.
set -eu
cd "$(dirname "$0")"
swift="xcrun swiftc -swift-version 5 -O -target arm64-apple-macos26.0"
if [ "${1:-}" = test ]; then
    $swift -parse-as-library Solid.swift Field.swift Battle.swift Mind.swift BattleTests.swift -o battle-tests
    exec ./battle-tests
fi
$swift main.swift Solid.swift Field.swift Battle.swift Mind.swift Stage.swift Screen.swift Sound.swift Speaker.swift Director.swift Hud.swift Figures.swift Autoplay.swift Moments.swift -o viewer
