#!/bin/sh
# Fetches SDL2 (window, touch, controllers, sound) into android/SDL. One version, named here, so everyone
# builds the same app.
set -e
cd "$(dirname "$0")"
VERSION=release-2.32.10
if [ -d SDL ]; then echo "android/SDL is already here"; exit 0; fi
git clone --depth 1 --branch "$VERSION" https://github.com/libsdl-org/SDL.git SDL
