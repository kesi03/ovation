# OVATION

OVATION is the firmware shell for the proposed [VIBE FM CLAP Host API](../CLAP-HOST-API.md). It is designed to host **one CLAP plugin at a time**, as either an instrument or an effect, without embedding the plugin GUI.

> **Status:** the host API is a feature request, not part of the current VIBE FM SDK. The default build is a playable 8-voice synth fallback and links no CLAP imports. Set `OVATION_CLAP_HOST_API=1` only after the host ships `vibe_clap_*` and `sdk/include/vibe_clap.h`.

## Routing

With a CLAP-capable host:

```text
[MIDI] -> [CLAP Instrument] -> output bus
```

or:

```text
[built-in synth / host audio] -> [CLAP Effect] -> output bus
```

The host owns native CLAP loading, audio scratch buffers, MIDI conversion and generated parameter controls. Firmware only selects a plugin, chooses a role, and calls `ov_clap_process()` at its audio insertion point.

## Controls

- Keys / pads / MIDI / DAW notes play the built-in synth and are forwarded by the host to a loaded CLAP instrument.
- Encoders 1–4: cutoff, resonance, attack, release. Encoder A: volume.
- K1: cycle **OFF → INSTRUMENT → EFFECT**.
- K2: next discovered `.clap` descriptor.
- K3: load the selected plugin into the current role.
- K4: rescan CLAP paths.
- K5: switch SOUND / CLAP pages.
- K6: unload the plugin.
- HOME: controls overview. DATA + ENTER reaches every displayed control (FOCUS).

## Custom Editor

`firmware/ovation/editor/index.html` ships inside `ovation.zip` and opens in the
VIBE FM VST / emulator Editor view. It stays a normal playable firmware without it.

There are two ways to supply a CLAP:

1. **Media path** — browse the host's media sources, type a path, or drop a
   `.clap` onto the VIBE FM window. The firmware saves it as `clap.path`.
2. **Upload** — choose a `.clap` up to **2 MiB**; the page chunks it through
   Editor messages into `VIBE FM/ovation/` media and stores the resulting path.

The Editor also shows host-discovered CLAP descriptors, role buttons
(OFF / INSTRUMENT / EFFECT), load / unload, the built-in synth's standard sliders,
generated CLAP parameter sliders, and a copy of the 480 × 320 display. It talks to
the firmware only through `window.vibe`.

## Test plugins

[`examples/`](examples/README.md) contains real Windows x64 `.clap` binaries
(Free Audio's example bundle, the CLAP validator plugin, and Surge XT /
Surge XT Effects) for testing both Editor source options. They are test assets:
the firmware does not execute them until the host API exists.

## Source layout

```text
firmware/ovation/main.c          playable fallback synth + CLAP insertion points
firmware/ovation/clap_bridge.h   firmware-side wrapper types and feature flag
firmware/ovation/clap_bridge.c   calls the proposed host imports when enabled
firmware/ovation/editor/         custom Editor page (media path + upload)
firmware/ovation/firmware.json
examples/                        real .clap test binaries + sources
scripts/build.sh                 build + vibe-check
sdk/                             vendored VIBE FM SDK
```

## Build

```sh
sh scripts/build.sh
```

With a host that implements the API:

```sh
OVATION_CLAP_HOST_API=1 sh scripts/build.sh
```

## Scripted test

```sh
sh scripts/build.sh
node scripts/test.mjs
```

`scripts/test-scene.json` plays two notes, switches SOUND/CLAP pages, cycles the role, tries a load, unloads, and writes `audio.wav` plus four PNG screenshots to the OS temp directory (`OVATION_TEST_OUT` overrides it). The runner fails on silence, NaN, slow draws or a missing screenshot.

## Host work required

See [CLAP-HOST-API.md](../CLAP-HOST-API.md). Acceptance target: Surge XT receives MIDI, produces audio and exposes generated parameter sliders; then Vital, sfizz-clap and ChowDSP plugins. `clap-validator` must report no host protocol errors.
