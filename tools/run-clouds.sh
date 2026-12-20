#!/usr/bin/env bash
set -euo pipefail
export XOVIUM_CLOUDS=1
exec "$(dirname -- "${BASH_SOURCE[0]}")/run.sh" "$@"
