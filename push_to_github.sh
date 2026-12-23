#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

REPO_URL="https://github.com/luke8558548/Mac-daw.git"

if [ ! -d ".git" ]; then
  git init -b main
fi

git add .
git commit -m "TabLogicDAW v1: Tracktion Engine, AU/VST3, lukedaw/1 sync, all 6 screens" || true

if git remote get-url origin >/dev/null 2>&1; then
  git remote set-url origin "${REPO_URL}"
else
  git remote add origin "${REPO_URL}"
fi

git push -u origin main
echo ""
echo "==> Pushed! Open https://github.com/luke8558548/Mac-daw/actions to watch the Apple Silicon build."
