# Gazebo flight and resource checks

These results come from one Ubuntu 24.04 x86-64 laptop with an NVIDIA GeForce RTX 4060 Laptop GPU, driver 580.196.07. Harmonic used Gazebo Sim 8.15.0 and Rendering 8.3.0. Jetty used Sim 10.6.0 and Rendering 10.1.0.

## Cost per rendered view

The table gives GPU time in milliseconds for the cloud pass, including the sky and final blend. Both profiles rendered a 1280 × 960 perspective RGB camera with 4× MSAA. The first 300 frames of each run were excluded.

| Gazebo | Profile | Frames with clouds | Median | 95th percentile | RSS change | Open file change |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| [Harmonic](results/harmonic.txt) | Balanced | 24,000 | 0.268 | 0.415 | 0 KiB | 0 |
| [Jetty](results/jetty.txt) | Balanced | 24,000 | 0.292 | 0.458 | 0 KiB | 0 |
| [Harmonic](results/harmonic-lite.txt) | Lite | 6,000 | 0.229 | 0.335 | 0 KiB | 0 |
| [Jetty](results/jetty-lite.txt) | Lite | 6,000 | 0.262 | 0.340 | 0 KiB | 0 |

For each row, the same number of frames was rendered with the cloud pass disabled first. The camera repeatedly climbed from 5 to 915 m, banked and descended. OpenGL timestamps bracketed the draw. Only the test synchronizes the GPU and reads timestamps. Total frame timings in the logs include that synchronization and vary with GPU clocks. Use the pass times directly. A full flight also has terrain, physics, encoding, GUI and potentially several other cameras.

NVML sampled process VRAM every 250 ms. Both balanced runs held at 169.19 MiB during the disabled sweep and 177.19 MiB during the enabled sweep, a difference of **8 MiB**. See the [Harmonic trace](results/harmonic-gpu.csv) and [Jetty trace](results/jetty-gpu.csv). The GUI and server run in different processes and each has its own resources. Peak allocation also depends on the largest view each process renders.

## Repeated camera changes

Each balanced test created and destroyed a second camera at 640 × 360 and cleared the renderer 200 times. The checks verified that camera listeners were removed and that there were no OpenGL errors. Process RSS rose by around 27 MiB during the first 30 cycles on both builds. It was stable from cycle 30 through the end. The measured change from cycle 10 to the end was 2,032 KiB and zero file descriptors. VRAM briefly reached about 195 MiB with the extra camera and repeated initialization.

No sustained growth was observed in these runs. This test can miss small leaks and cannot establish behavior on all drivers or in long flights. The automated limits are less than 16 MiB RSS growth after warmup and no increase in open file descriptors. Review the VRAM trace separately.

## Published camera streams

The example world ran with front and downward cameras at a requested 30 Hz. Both streams were checked for distinct RGB content and at least 160 frames. Rates exclude the first 30 frames.

| Mode | Front Hz | Down Hz |
| --- | ---: | ---: |
| Harmonic server | 30.27 | 30.25 |
| Harmonic GUI plus server | 29.94 | 29.92 |
| Jetty server | 29.99 | 29.96 |
| Jetty GUI plus server | 29.82 | 29.81 |

The installed Jetty launcher was also exercised with a Cessna and PX4. Both GUI and server logged a successful draw. The other simulators have separate rendering paths. These timings apply only to Gazebo.

## Reproduce

Run from the repository after building both releases. A working GPU OpenGL context is required. The stream tests need the matching Gazebo Transport Python bindings and NumPy. Use a graphical session for the GUI tests. On a dual install, both Gazebo message descriptor sets may emit duplicate protobuf registration warnings. Check the actual test exit status, delivered images and plugin logs.

```bash
set -e
for d in harmonic jetty
do
  ctest --test-dir "build-$d" --output-on-failure
  python3 tests/server.py "$d"
  QT_QPA_PLATFORM=xcb python3 tests/server.py "$d" --gui
  (cd "build-$d" && CLOUD_CAPTURE=1 python3 ../tests/gpu.py 24000 200)
  CLOUD_DIVISOR=3 CLOUD_SAMPLES=26 "build-$d/cloud_flight" 6000 3
done
```

The NVIDIA wrapper uses NVML device 0 and writes `gpu.csv` and `flight.log` in the build directory. On other GPUs run `./cloud_flight 24000 200` directly there. `CLOUD_CAPTURE=1` saves PPM images including a foreground occlusion check and views from below, inside and above the cloud layer.

## Other simulator checks

- The Unreal 5.6 project built on Linux and ran with PX4 offscreen using Vulkan. Captures confirmed a broken cloud layer from below and above. The test checks horizontal contrast in the sky as well as actor registration. The module uses a tagged, low-priority sampling distance for the cloud layer, and removes that setting when the world shuts down.
- Isaac Sim rendered a flat-ground test scene with an aircraft and the baked MDL material. Standard deviation of the red channel dropped from 19.84 below the bank to 9.69 inside and returned to 16.25 above. This checks camera appearance with a static aircraft. The optional SIH viewer was unavailable.
- FlightGear 2020.3.18 reported 3D clouds enabled, coverage scattered, base 1,050 ft, thickness 1,181 ft and range 6,500 m for the zero-elevation test. This checks live properties in the simulator. The test uses its own profile and does not launch the PX4 bridge.
