# Xovium Clouds

Fly under, through and above drifting cumulus in Gazebo Harmonic and Jetty. The same opt-in launcher also configures the Xovium Unreal Engine, Isaac Sim and FlightGear backends.

![Sunlit cloud tops viewed from a banked Jetty camera](docs/clouds.jpg)

## Start a flight

From this repository, with Xovium installed in the adjacent `xovium` directory, build for the installed Gazebo release and launch the Cessna.

```bash
python3 tools/install.py ../xovium --gazebo jetty
../xovium/scripts/run-clouds.sh gazebo-jetty --model cessna --no-qgc
```

The default layer starts 320 m above the simulation origin and extends to 680 m. Climb through it or bring the layer closer for a short test. Heights are relative to the origin and stay level across hills.

```bash
XOVIUM_CLOUD_BASE=80 XOVIUM_CLOUD_HEIGHT=160 XOVIUM_CLOUD_QUALITY=lite \
  ../xovium/scripts/run-clouds.sh gazebo-jetty --model cessna --no-qgc
```

The regular `scripts/run.sh` keeps its default behavior. The new launcher sets `XOVIUM_CLOUDS=1` for one run and accepts the usual Xovium options. The installer adds a guarded import in `scripts/lib/session-model.py` and keeps generated worlds under the session log directory. Original worlds and vehicle models stay untouched. Run the installer again if a Xovium update replaces that script. To detach the import, run `python3 tools/install.py ../xovium --remove-hook`. This leaves the installed files available for reuse. The Unreal module checks the environment independently.

## Choose backends

Install just the backends you have. All options can be combined.

```bash
python3 tools/install.py ../xovium --gazebo harmonic jetty --isaac --unreal
../xovium/scripts/run-clouds.sh gazebo-harmonic --model cessna
../xovium/scripts/run-clouds.sh isaac --model cessna
../xovium/scripts/run-clouds.sh unreal-engine --model cessna
../xovium/scripts/run-clouds.sh flightgear --model cessna
```

Run one flight at a time. Xovium's PX4 build selects the active Gazebo release. The two renderer builds can coexist, and the standalone demo below works independently of PX4. Use Xovium's normal backend selection to change the PX4 build.

| Backend | What renders |
| --- | --- |
| Gazebo Harmonic and Jetty | Ogre2 OpenGL perspective RGB cameras and the 3D GUI use the volume shader. The layer drifts east at 4 m/s and north at 1 m/s in simulation time. |
| Unreal Engine 5.6 | A transient volumetric cloud actor uses a locally scaled instance of the engine cloud material. An existing map cloud actor takes precedence. Use a graphical session or `-- --offscreen` for rendering. |
| Isaac Sim | A single non-colliding USD mesh samples the same baked density and daylight on three sets of cross sections. The cloud bank is static, fades at the edges of a 4.8 km square and adds a blue tint to the default sky light. Thin slices can show at grazing angles. Kit loads materials synchronously during setup. |
| FlightGear | The adapter requests scattered native 3D clouds, 6.5 km cloud visibility and 14 km scene visibility. It disables live METAR updates for the session so weather cannot override the layer. The base is converted to feet above sea level using `SIM_ALT`. |
| SIH | Physics-only SIH has no view. If the optional Xovium `sih-view` launcher is installed, it receives the Isaac USD layer. Its final appearance depends on the viewer's MDL support. |

### Build prerequisites

Use Linux x86-64, Python 3.11 or newer, NumPy, CMake 3.22+, a C++17 toolchain with GNU assembler, zlib and OpenGL development headers. Install the matching simulator and development packages. The tested Ubuntu 24.04 combinations were Gazebo Sim 8, Rendering 8 with Ogre2, gz-plugin 2 and Qt 5 Quick for Harmonic, and Sim 10, Rendering 10 with Ogre2, gz-plugin 4 and Qt 6 Quick for Jetty.

The Isaac baker and the Unreal capture test additionally require Pillow. Unreal requires the Xovium engine and project build toolchain. The installer copies `unreal/XoviumClouds` into the project plugin directory and rebuilds the Linux editor target. Close the editor first. FlightGear only needs the launcher installation and an available `fgfs`. The launcher honors `FG_BINARY`, searches the session PATH and supports a local Ubuntu extraction at `tools/flightgear/usr` in the Xovium installation. Simulator runtimes and third-party aircraft assets are excluded from this repository.

## Try Gazebo alone

```bash
for d in harmonic jetty
do
  cmake -S . -B "build-$d" -DGZ_DISTRO="$d" -DCMAKE_BUILD_TYPE=Release
  cmake --build "build-$d" -j4
done
./tools/demo.sh harmonic
# After closing that window
./tools/demo.sh jetty
```

The [sample world](examples/clouds.sdf) has a free camera and two 30 Hz RGB streams at `/clouds/front` and `/clouds/down`. Set `GZ_PARTITION` to the same value in the launcher and any external subscriber. The demo creates an isolated partition by default. On a dual install, the demo selects the matching engine library explicitly.

For your own world, add the `xovium::Clouds` world plugin alongside the Sensors system and add `XoviumCloudsGui` alongside the existing GUI plugins. Use matching values in the two blocks. The build directory must be on both `GZ_SIM_SYSTEM_PLUGIN_PATH` and `GZ_GUI_PLUGIN_PATH`.

| SDF option | Default | Meaning |
| --- | ---: | --- |
| `base_m` | 320 | Layer base in local Z, in metres |
| `thickness_m` | 360 | Layer depth in metres |
| `density` | 0.024 | Extinction per metre in dense regions |
| `range_m` | 6500 | Maximum sampled distance with a soft fade |
| `wind_east`, `wind_north` | 4, 1 | Drift in metres per second |
| `samples` | 40 | Maximum samples along a ray, from 8 to 96 |
| `divisor` | 2 | Divide each image dimension by 1 to 4 |
| `sky` | true | Set false to keep the scene's existing background |

The launcher accepts `XOVIUM_CLOUD_BASE` from 1 to 30,000 m, `XOVIUM_CLOUD_HEIGHT` from 20 to 5,000 m and `XOVIUM_CLOUD_QUALITY` of `balanced` or `lite`. Lite uses 26 samples at one-third width and height in Gazebo and reduces view samples in Unreal. FlightGear and Isaac have one profile each.

## Rendering and limits

The Gazebo plugin bakes a periodic 256 × 256 × 40 field of density and directional lighting plus a small 3D detail texture at build time. The data ships inside each plugin. Rays skip clear regions and stop once nearly opaque. Each renderer reuses one scratch texture capped at 1280 × 800. There are no per-frame volume uploads, particle spawns or extra physics updates.

The cloud layer is visual. It has no collision shape, produces no turbulence and leaves Gazebo depth and lidar measurements unchanged. Near foregrounds are protected by a depth test using the opacity-weighted distance of the cloud. Occlusion of terrain and objects embedded in the cloud is approximate. Daylight and the baked light direction are fixed. The pattern repeats over long flights.

## Verification

See the [measurements, test commands and memory traces](docs/performance.md). For optional renderer checks, run the following from the repository after installing the corresponding backends. They use a local display or GPU, simulator processes and isolated test views. Leave the selected test ports and instances free.

```bash
python3 tests/flightgear.py ../xovium
python3 tests/isaac.py ../xovium
python3 tests/unreal.py ../xovium
```

FlightGear reads the initialized weather properties on loopback port 19472. Isaac uses instance 124 and a static aircraft on a flat fixture. It checks for reduced contrast inside the layer. The first Kit launch may spend several minutes compiling shaders. Rerun after caching if the initial captures time out. Unreal runs the paired PX4 and offscreen renderer on instance 8. Inspect the views under `out/`. These are functional tests. Only the Gazebo renderer has long-run performance measurements.

To generate an 18-second local Gazebo fly-through with the installed Xovium Cessna, use the commands below. The preview follows a scripted chase camera at five times simulation speed. It requires about 1.5 GB for the intermediate RGB file.

```bash
cmake --build build-jetty --target cloud_preview
mkdir -p out
build-jetty/cloud_preview ../xovium/simulation/gazebo-jetty/models out/chase.rgb
ffmpeg -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i out/chase.rgb \
  -c:v libx264 -crf 16 -pix_fmt yuv420p -movflags +faststart out/cloud-flight.mp4
```
