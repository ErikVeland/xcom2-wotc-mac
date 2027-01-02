#!/bin/sh
# Builds the viewer next to its sources. Needs Xcode 26 or later.
set -eu
cd "$(dirname "$0")"
xcrun swiftc -swift-version 5 -O -target arm64-apple-macos26.0 main.swift Walker.swift -o viewer
