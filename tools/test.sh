#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${IDF_PATH:?Activate ESP-IDF before running tests}"
python3 tools/bootstrap.py
for name in feeds wifi_recovery vpn_gate coord_buffer_trim bounded_netmap jimmy setup_status; do
  python3 "tests/test_${name}.py"
done
node calendar/test.mjs
