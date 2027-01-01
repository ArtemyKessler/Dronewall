#!/usr/bin/env bash
# Installs what the other scripts need on a clean Debian or Ubuntu machine. Run as root.
set -euo pipefail
dpkg --add-architecture amd64
apt-get update -qq
DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
  cmake ninja-build g++ g++-mingw-w64-x86-64-posix wine wine64 xvfb openbox ffmpeg curl unzip zip python3 python3-numpy python3-scipy \
  libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev
