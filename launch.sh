#!/bin/sh
set -eu
cd "$(dirname "$0")"
umask 077
# Keep trusted keys in memory, separate from the system SSH server.
export HOME=/run/banana/rgdsssh
mkdir -p "$HOME"
mkdir -p data 2>/dev/null || :
export SDL_VIDEODRIVER=evdev SDL_BANANA_PANELS=stack SDL_BANANA_TOP=${BANANA_TOP:-DSI-2}
exec ./bin/rgdsssh
