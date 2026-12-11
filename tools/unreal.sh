#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
base=$(cd -- "${1:?Pass the Xovium installation directory}/simulation/unreal-engine" && pwd)
project="$base/bridge/Unreal"
destination="$project/Plugins/XoviumClouds"
mkdir -p "$destination"
cp -Rp "$root/unreal/XoviumClouds/." "$destination/"
exec bash "$base/engine/Engine/Build/BatchFiles/Linux/Build.sh" PX4UnrealEditor Linux Development \
    "$project/PX4Unreal.uproject" \
    -WaitMutex -NoHotReloadFromIDE -NoUBA -NoUBALocal -MaxParallelActions=3
