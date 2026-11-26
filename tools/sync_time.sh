#!/usr/bin/env bash
# Create the Python venv on first run (or when requirements change), then run sync_time.py.
# Any arguments are passed through, e.g.: tools/sync_time.sh --check
set -euo pipefail

TOOLS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VENV="$TOOLS_DIR/../.venv"
REQ="$TOOLS_DIR/requirements.txt"
STAMP="$VENV/.requirements.stamp"

if [ ! -x "$VENV/bin/python" ]; then
    echo "Creating venv in $VENV"
    python3 -m venv "$VENV"
fi

if [ ! -f "$STAMP" ] || [ "$REQ" -nt "$STAMP" ]; then
    echo "Installing requirements"
    "$VENV/bin/pip" install -q --disable-pip-version-check -r "$REQ"
    touch "$STAMP"
fi

exec "$VENV/bin/python" "$TOOLS_DIR/sync_time.py" "$@"
