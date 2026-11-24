#!/usr/bin/env bash
# Launch the sample without changing which simulator Xovium uses for PX4.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
case "${1:-}" in
    harmonic) major=8; engine=gz-rendering8 ;;
    jetty) major=10; engine=gz-rendering ;;
    *) echo "Usage: $0 harmonic|jetty [-s]" >&2; exit 2 ;;
esac
build="$root/build-$1"
shift
if [[ ! -f $build/libXoviumClouds.so || ! -f $build/libXoviumCloudsGui.so ]]; then
    echo "Build this Gazebo release first. See README.md" >&2
    exit 1
fi
libs=/usr/lib/x86_64-linux-gnu
ogre="$libs/gz-rendering-$major/engine-plugins/lib$engine-ogre2.so"
[[ -f $ogre ]] || ogre=ogre2
export GZ_SIM_SYSTEM_PLUGIN_PATH="$build:$libs/gz-sim-$major/plugins${GZ_SIM_SYSTEM_PLUGIN_PATH:+:$GZ_SIM_SYSTEM_PLUGIN_PATH}"
export GZ_GUI_PLUGIN_PATH="$build${GZ_GUI_PLUGIN_PATH:+:$GZ_GUI_PLUGIN_PATH}"
export GZ_IP=${GZ_IP:-127.0.0.1} GZ_PARTITION=${GZ_PARTITION:-xovium_cloud_demo_$$}
exec gz sim --force-version "$major" -r --render-engine "$ogre" "$root/examples/clouds.sdf" "$@"
