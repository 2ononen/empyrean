# EMPYREAN — generative ambient worlds for the M-VAVE FM-1

Alternative firmware for the M-VAVE FM-1. Fourteen ambient **worlds** play by themselves: evolving drones, a sub, a
texture (wind, rain, embers, singing air, sea, deep rumble) and generative events (bells, plucks, swells,
cinematic hits) in the world's mode. The keys play one of fifteen engines over it (from pad, glass and choir to violin, sitar, saxophone, didgeridoo, singing bowl, handpan, shakuhachi, kalimba and a dubstep GROWL bass), with velocity and pressure,
optionally locked to the world's scale and chord, or through the **BLOOM** generative arpeggiator. Everything
runs through a chorus, a ping-pong tape delay and a shimmer FDN reverb with freeze.

It is an app on [fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0), which sits on
[felucca-bsp](https://github.com/hugelton/felucca-bsp). The manual is [docs/MANUAL.md](docs/MANUAL.md).

## Files

| Path | What |
| --- | --- |
| `app.h`, `app.c` | the app: panel, keys, pages, screen, saving, the CPU guard |
| `dsp/empyrean_dsp.h`, `dsp/empyrean_dsp.c` | the sound engine (its own -O2 unit): composer, drones, textures, events, the six engines, effects |
| `fm1.toml` | the build's settings (fm1-base `tools/build.py`) |
| `words.tsv` | screen-reader words |
| `tests/basic.txt` | a host-simulator script (keys, pages, worlds, save, reboot) |

## Build

You need fm1-base with its submodule, JieLi's Linux toolchain and three files of the AC79 SDK (fm1-base's README
says how: `tools/get_toolchain.sh` or `tools/setup_toolchain.sh`).

```sh
git clone --recursive https://github.com/charlesvestal/fm1-base
cp -r empyrean fm1-base/
cd fm1-base
python3 tools/build.py empyrean            # -> empyrean/build/empyrean.fwsc (plus the loader)
python3 tools/build.py empyrean --host     # the host simulator
empyrean/build/host/empyrean_host empyrean/tests/basic.txt empyrean/build/host
python3 tools/build.py empyrean --web      # the browser emulator (needs emcc)
```

## Install

Back up your FM-1's flash first, as for any alternative firmware. Then either fm1-base's web installer page
(Chrome or Edge, built with `--web`) or:

```sh
python3 tools/fm1_install.py empyrean/build/empyrean.fwsc
```

To go back, install M-VAVE's firmware or another one the same way. If an install is interrupted and the FM-1
stays dark, felucca-bsp's README covers the chip's update mode (`WL80UBOOT`) and `fm1_rescue`.

## Resources

- RAM: the delay lines and the reverb take about 231 KB of the pool (16 string lines 32 KB, the sitar's sympathetic
  strings 6 KB, chorus 8 KB, tape delay 88 KB as 16-bit (the grains read it too), reverb 81 KB, shimmer 16 KB,
  diffusers 4 KB); the screen canvas is cut to 240 x 80 (38 KB). Bluetooth is off (`ble = false`) to leave that
  room. If the build reports the pool short, lower `DL_N` (the delay's length) in `dsp/empyrean_dsp.c` first.
- CPU: one core, float. 8 key voices, 6 event voices, 4 drones, a sub, a texture and the effects. The app watches
  `plat_cpu_pct()` and, near the budget, lowers the key polyphony (to 3), then goes ECO (3 event voices, no chorus);
  the footer shows VOICES n and ECO when it does.

## Licence

MPL-2.0, as fm1-base. Copyright (C) 2026 Axo.
