# Xovium Clouds

Fly under, through and above drifting cumulus in Gazebo Harmonic and Jetty. The same opt-in launcher also configures the Xovium Unreal Engine, Isaac Sim and FlightGear backends.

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

