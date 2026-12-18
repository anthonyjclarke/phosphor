#!/usr/bin/env bash
# Builds the simulator if needed and serves it on this computer only: http://localhost:8349
set -euo pipefail
cd "$(cd "$(dirname "$0")" && pwd)/.."
PORT="${1:-8349}"
sim/build.sh
echo "Phosphor simulator: http://localhost:${PORT}  (Ctrl+C stops it)"
exec python3 -m http.server "$PORT" --bind 127.0.0.1 --directory sim/build/site
