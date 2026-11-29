# CLAP test plugins

Real Windows x64 `.clap` binaries for exercising OVATION's Editor and the proposed
[VIBE FM CLAP Host API](../../CLAP-HOST-API.md). They are **test assets only**:
the firmware does not load or execute native shared libraries. A host that implements
`vibe_clap_*` would discover and instantiate them; today they are here to test the
Editor's **media path** and **small-upload** flows.

All files contain the `clap_entry` export. SHA-256 prefixes are included so you can
tell a partial upload from a complete one.

| File | Size | What it is good for |
| --- | ---: | --- |
| `free-audio/clap-plugins/clap-plugins.clap` | 1,075,712 B | Official Free Audio example bundle: many descriptors in one binary (synth, gain, SVF, latency, metering, transport, etc.). Great for discovery and generated parameter sliders. |
| `free-audio/clap-validator-plugin/clap-validator-plugin.clap` | 944,128 B | Host-validation plugin from Free Audio; useful for protocol/edge-case checks once the host API exists. |
| `surge-xt/Surge XT.clap` | 22,289,408 B | Complex instrument with a large parameter set — the primary acceptance target. |
| `surge-xt/Surge XT Effects.clap` | 10,331,648 B | Effect-only build for the INSTRUMENT → EFFECT routing path. |

The two Free Audio bundles are below the Editor's 2 MiB upload cap; the Surge XT
binaries must be selected by **media path**.

## How to use them

1. Install/build `ovation.zip` and open the custom Editor.
2. **Media path:** point at one of these files, or drop it onto the VIBE FM window.
   The firmware stores the path in `clap.path` and reports it in the Editor.
3. **Upload:** choose one of the smaller files in the Editor's *Upload small .clap*
   card. It is chunked into `VIBE FM/ovation/` media and the path is stored. The
   larger Surge files are rejected with a message telling you to use a media path.
4. Press **REFRESH PLUGINS**, choose **INSTRUMENT** or **EFFECT**, then
   **LOAD SELECTED**. With the current SDK these buttons only exercise the
   firmware status path; real loading needs the host API.

## Sources and licences

- `free-audio/clap-plugins` — <https://github.com/free-audio/clap-plugins>,
  commit `8c7e30f604b7d4f5c8cc450a56b041fada8d47a0`. Built locally with
  `cmake --preset ninja-headless && cmake --build --preset ninja-headless --config Release`
  using Zig 0.13.0 as the C/C++ compiler. Apache-2.0; see `LICENSE`.
- `free-audio/clap-validator-plugin` — <https://github.com/free-audio/clap-validator-plugin>,
  commit `4856f34ff1b7df35bceb89f1cf5e67361cacf3e5`. Built locally with CMake/Ninja
  and Zig 0.13.0. MIT; see `LICENSE`.
- `surge-xt` — extracted from the Windows plugins-only archive of the
  [Surge XT nightly release](https://github.com/surge-synthesizer/surge/releases/tag/Nightly)
  dated 2026-11-27 (`surge-xt-win64-NIGHTLY-2026-11-27-223f049-pluginsonly.zip`).
  GPL-3.0; see `LICENSE`.

These binaries were not modified after download/build. They are Windows x64
shared modules; hosts on other platforms need the matching build.
