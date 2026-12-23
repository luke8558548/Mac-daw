#!/usr/bin/env bash
set -euo pipefail

APP_PATH="${1:-}"
BUNDLE_ID="${2:-nz.activatemusic.tablogicdaw}"

if [[ -z "$APP_PATH" || ! -d "$APP_PATH" ]]; then
    echo "sign_app.sh: app bundle not found: $APP_PATH" >&2
    exit 0
fi

# Prefer a stable local Code Signing certificate so macOS remembers
# Privacy & Security -> Microphone ("Always Allow") across rebuilds!
SIGN_ID="${TABLOGIC_SIGN_IDENTITY:-}"

if [[ -z "$SIGN_ID" ]]; then
    if security find-identity -v -p codesigning 2>/dev/null | grep -q '"TabLogicDAW Local Dev"'; then
        SIGN_ID="TabLogicDAW Local Dev"
    else
        # Fall back to any Apple Development certificate if installed
        APPLE_DEV=$(security find-identity -v -p codesigning 2>/dev/null \
            | sed -n 's/.*"Apple Development: \([^"]*\)".*/Apple Development: \1/p' | head -n 1 || true)
        if [[ -n "$APPLE_DEV" ]]; then
            SIGN_ID="$APPLE_DEV"
        fi
    fi
fi

if [[ -n "$SIGN_ID" ]]; then
    echo "Signing TabLogicDAW.app with stable identity: $SIGN_ID"
    codesign --force --sign "$SIGN_ID" --identifier "$BUNDLE_ID" "$APP_PATH"
else
    # Ad-hoc sign with explicit bundle ID so Info.plist is bound cleanly
    codesign --force --sign - --identifier "$BUNDLE_ID" "$APP_PATH"
fi
