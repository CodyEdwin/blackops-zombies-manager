#!/usr/bin/env bash
# run-tests.sh - run unit tests and headless CLI smoke checks.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$ROOT"

echo "== Build =="
make all
echo "== Unit tests =="
make test
echo "== CLI smoke checks =="
./build/bin/zombies-manager --version
./build/bin/zombies-manager --list-maps | grep -q '^zombie_theater|Kino der Toten|Base|installed|base$'
./build/bin/zombies-manager --print-command zombie_theater | grep -q 'ZOMBIES_MANAGER_START_MAP=zombie_theater'
./build/bin/zombies-manager --print-command --menu | grep -q 'monkeytoy'
if ./build/bin/zombies-manager --print-command --menu | grep -q 'ZOMBIES_MANAGER_START_MAP'; then
    echo "menu command unexpectedly contains ZOMBIES_MANAGER_START_MAP" >&2
    exit 1
fi
echo "All checks passed."
