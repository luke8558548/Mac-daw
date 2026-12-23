#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

if ! command -v git >/dev/null 2>&1; then
  echo "Error: git is required. Run: xcode-select --install"
  exit 1
fi

if ! command -v cmake >/dev/null 2>&1; then
  echo "Error: cmake is required. Install with: brew install cmake"
  exit 1
fi

if [ ! -d "tracktion_engine/.git" ]; then
  echo "==> Cloning Tracktion Engine + matched JUCE submodule..."
  git -c url."https://github.com/".insteadOf="git@github.com:" clone --branch develop --depth 1 --recurse-submodules --shallow-submodules https://github.com/Tracktion/tracktion_engine.git
else
  echo "==> tracktion_engine already present."
fi

echo "==> Configuring CMake (Apple Silicon / arm64)..."
cmake -B build -DCMAKE_BUILD_TYPE=Release

echo "==> Building TabLogicDAW..."
cmake --build build --config Release -j"$(sysctl -n hw.ncpu)"

APP_PATH="$(pwd)/build/TabLogicDAW_artefacts/Release/TabLogicDAW.app"
echo ""
echo "==> Build succeeded!"
echo "    App: ${APP_PATH}"

if [ "${1:-}" = "--run" ]; then
  echo "==> Launching TabLogicDAW..."
  open "${APP_PATH}"
fi
