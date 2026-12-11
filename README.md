# PS5 FPS Monitor Overlay

<sub>Latest tested build: `v1.0.16-beta.17` — adds independently configurable LAG, worst-frame, render-rate and scanout-rate telemetry visibility, with consistent unavailable-data handling.</sub>

A native in-game performance HUD for jailbroken PlayStation 5 consoles. The shipped payload is based on **[rawalakshay/fps-monitor-panel](https://github.com/rawalakshay/fps-monitor-panel)**. The upstream implementation is the active product foundation; this repository retains its source, build system, settings app, license and notices under `upstream/fps-monitor-panel/`.

> **Current development branch:** `refactor/reference-monitor-integration`  
> **Current validation target:** PS5 firmware 13.60. A successful cross-build and passing host tests do not, by themselves, prove that every firmware-dependent sensor is available or correctly interpreted on hardware.

## Current feature set

### FPS and frame-time monitoring

The upstream monitoring pipeline provides:
- Live FPS and current frame time.
- Ten-second AVG and LOW statistics, with the LOW label reflecting whether it is derived from per-frame data.
- FPS target inference/tracking and good/warning/bad performance states.
- FPS and frame-time history charts, a stability indicator, session statistics, and hitch/stall detection.
- **LAG**: estimated hitch events per minute over a rolling 60-second window.
- **WORST FRAME**: longest observed frame/stall over the same rolling window.
- Independent **RENDER** and **SCANOUT** rate readings when their respective raw counters are valid.
- A 7.5-second frame-time graph.
- Detail modes: `minimal`, `compact`, `panel`, and `full`.
- Themes: `classic`, `mono`, `aurora`, `vice`, `emerald`, `sunset`, `arctic`, `crimson`, and `gold`.

### Frame-generation FPS detection and Safe Mode

The FPS pipeline can report the display scanout rate when frame-generation output is materially ahead of the game's own render rate. It uses the existing PS5 `/dev/dce` display-flip counter; when scanout is at least 1.25× the available render rate, the HUD selects scanout as the displayed FPS source. The existing calibrated multi-pass path and ordinary render-rate behavior are preserved.

This is a passive telemetry approach: the overlay does not read frame-generation payload memory, submit VideoOut flips, add a frame-generation hook, or add another sampler/thread. The scanout-led detection was hardware-tested successfully with **PS5-MVFG** and **LPZ-Framegen**. Compatibility with other payloads depends on whether their generated frames are reflected in the sampled display scanout counter.

#### Frame-generation Safe Mode

Set this option under the existing `[overlay]` section of `config.ini`:

```ini
framegen_safe_mode=true
```

- Default: `false` (normal telemetry behavior is unchanged).
- When enabled for PS5-native titles, the daemon skips AGC process-memory discovery and ring/global counter reads.
- FPS continues to use the existing `/dev/dce` scanout sampler, so the displayed rate is based on frames reaching the display path.
- No additional sampler, thread, game hook, VideoOut hook, or payload-memory access is introduced.
- The setting is parsed and serialized by the existing settings system and can be changed through the INI configuration.

Safe Mode reduces the overlay's AGC telemetry interaction; it is **not** a universal overlay compatibility switch. The existing ShellUI HUD injection path remains active, so it cannot guarantee freedom from conflicts with another overlay that hooks the same ShellUI lifecycle. PS4 BC hook behavior is unchanged.

### LAG and worst-frame metrics

The overlay derives these two readings from the existing FPS producer and `FrameTimeline`; it does not add a game-process hook, VideoOut hook, high-frequency poller or worker thread.

- **LAG** is the estimated number of detected hitch events per minute, measured over the rolling 60-second history (or the available history while the timeline is warming up).
- **WORST FRAME** is the longest frame time observed in that same rolling window, including a stall that is still in progress.
- LAG uses a dedicated threshold of at least `1.5 × target frame time` (for example, 50 ms at 30 FPS or 25 ms at 60 FPS). The legacy HITCH alert threshold remains unchanged at `max(100 ms, 3 × target frame time)`. 
- The producer publishes aggregated spans at about 30 Hz, not individual frame timestamps. Each qualifying completed span is counted once, and an ongoing stall is counted once; therefore LAG is an estimated frame-pacing metric, not an exact per-frame hitch count.
- These values do **not** measure input-to-display latency or physical display response time. They apply to any game for which the existing FPS producer supplies usable frame-count telemetry.
- The web settings page exposes independent `show_lag` and `show_worst_frame` switches (both default `true`).

### Render and scanout counter telemetry

The shared FPS sample carries backward-compatible raw counter deltas while retaining its 128-byte layout and existing seqlock semantics. The overlay converts each valid delta/elapsed-time pair into a rate; it does not reconstruct or claim individual frame presentation timestamps.

- **RENDER** reports the selected render-counter rate and identifies its source: `AGC`, `GLOBAL`, or `BC SUBMIT`. `BC SUBMIT` counts flip submissions; it is not proof of actual presentation.
- **SCANOUT** reports the independent DCE scanout-counter rate. It is a display-path rate, not a per-frame display-latency measurement.
- Render and scanout validity are independent. Either metric is hidden when its counter is unavailable or its visibility switch is disabled.
- Frame-generation Safe Mode intentionally skips PS5-native AGC sampling, so **RENDER may be unavailable** while SCANOUT remains available. This is expected behavior, not a rendering fault.
- Sampling continues to use the existing approximately 33 ms cadence. No additional game hook, VideoOut hook, high-frequency DCE poller, or worker thread is introduced.
- The source counters are aggregate counters sampled over intervals. They do not provide exact per-frame timestamps, queue depth, or input-to-display latency.

### System telemetry

The ShellUI sampler independently tracks CPU load and temperature, SoC temperature, GPU core-rail power, system RAM, VRAM, fan duty, CPU/GPU clocks, M.2 SSD temperature, SoC power and the console IPv4 address.

| Reading | Implementation / meaning | Important qualification |
|---|---|---|
| CPU load | Per-core sampling; displayed aggregate is the mean across the sampled cores | Retains the upstream per-core calculation |
| CPU temperature | `sceKernelGetCpuTemperature` | Firmware/API dependent |
| GPU temperature | SoC sensor channel 0 | This is an APU/SoC sensor reading, not a separately verified GPU-die sensor |
| GPU power | GPU core rail from `sceKernelGetSocPowerConsumption` | Power-based proxy; there is no GPU busy/utilization counter claimed here |
| System RAM | System page-table statistics | Separate from VRAM |
| VRAM | `get_page_table_stats` with the VRAM page-table selector | Page-table type/units still require target-console validation |
| Fan duty | Optional `sceKernelGetCurrentFanDuty`, converted from 0–1024 to percent | Hidden/unavailable when the optional symbol or valid reading is unavailable |
| CPU clock | Highest reported core clock, with kernel-frequency fallback | Firmware/API dependent |
| GPU clock | SoC GFXCLK domain 20 | Firmware/API dependent |
| SSD temperature | SoC sensor channel 2 (M.2 NVMe) | Firmware/API dependent |
| SoC power | Sum of the eight reported power-rail readings | Distinct from the GPU core-rail reading; decoder requires hardware validation |
| IP address | Console IPv4 from the network helper | Visibility is configurable |

Each reading carries independent validity state. Failed, unavailable or out-of-range readings are represented as unavailable (a dash), rather than being displayed as a misleading zero. A failure in one source does not stop other telemetry sources from updating.

### Overlay settings and live reload

The settings UI controls overlay enablement, edge, alignment, margin, detail level, theme, text size, background opacity, metric visibility and order, frame-graph visibility/opacity, and the extra FPS pill. All 13 system metrics can be reordered independently of their visibility state; see [Reorderable system metrics](#reorderable-system-metrics). Settings are stored in the upstream INI configuration.

The settings UI provides independent visibility switches for **LAG**, **Worst frame**, **Render rate**, and **Scanout rate**. Render rate can be unavailable in frame-generation Safe Mode; scanout rate is sourced independently from DCE. The ShellUI side checks for configuration changes about once per second and applies updates without requiring the payload to be restarted. If the config file is temporarily missing, the last loaded settings remain active.

### Reorderable system metrics

The settings page includes a **Metric order** control with up/down actions for all 13 system metrics:

1. CPU — `cpu`
2. GPU — `gpu`
3. Memory — `memory`
4. Fan speed — `fan`
5. IP address — `ip`
6. CPU clock — `cpu_clock`
7. GPU clock — `gpu_clock`
8. SSD temperature — `ssd_temp`
9. SoC power — `soc_power`
10. LAG — `lag`
11. Worst frame — `worst_frame`
12. Render rate — `render_rate`
13. Scanout rate — `scanout_rate`

The order is independent of each metric's visibility. Hidden metrics stay in the saved sequence and return to their chosen position when made visible again. The scene builder applies this same order in both compact and panel system-metric layouts.

**What is not part of this reorder control:** FPS/chart components and the internal layout groups are separate scene elements. The older six-slot `overlay.order` setting is also distinct; it is not the nine-item standalone monitor `metrics_order` sequence.

The order is serialized as `overlay.metrics_order` in `config.ini`, and is persisted with the other settings. The web settings API accepts the complete 13-item sequence only: missing IDs, duplicates, unknown names and malformed sequences are rejected. The scene-side normalizer also removes invalid/duplicate IDs and appends any missing IDs defensively.

Default:
```ini
metrics_order=cpu,gpu,memory,fan,ip,cpu_clock,gpu_clock,ssd_temp,soc_power,lag,worst_frame,render_rate,scanout_rate
```

Example (reverse sequence):
```ini
metrics_order=scanout_rate,render_rate,worst_frame,lag,soc_power,ssd_temp,gpu_clock,cpu_clock,ip,fan,memory,gpu,cpu
```

Reordering is a draft until **Save** is pressed. **Discard** restores the last saved order; the reset action restores defaults while retaining the master enabled state.

## Architecture and source map

The shipped artifact is `fps-monitor.elf`. It contains two cooperating parts:

1. **Payload/host module** (`source/fps_monitor/source/`): payload entry point, FPS sampling support, settings loading, web server/config API, ShellUI process discovery, injection and watchdog/recovery.
2. **Embedded ShellUI module** (`source/fps_monitor/shellui/` plus `source/shellui/`): injected into `SceShellUI`; reads system telemetry, builds overlay scenes and renders them using the system UI2 widgets. Nothing in the active design requires rendering widgets inside the game process.

The imported implementation is pinned by `upstream/FPS_MONITOR_PANEL_UPSTREAM_COMMIT`. The former top-level `src/` and `include/` code is retained as a historical/reference implementation; its separate loader, injector, daemon and HUD renderer are **not** the active build architecture.

### Important implementation files

| File | Responsibility |
|---|---|
| `source/fps_monitor/source/main.cpp` | Payload entry point, settings policy, ShellUI readiness checks, injection supervision and watchdog |
| `source/fps_monitor/shellui/main.cpp` | ShellUI module entry point, Mono/ShellUI symbol resolution, game container discovery, render-hook installation and settings reload |
| `source/fps_monitor/shellui/monitor_overlay.cpp` | FPS/system sampling, rolling LAG/WORST FRAME derivation, `sample_system()`, `scene_render()`, `OnRender_Hook()` |
| `source/fps_monitor/source/web_config.hpp` | Settings API schema/helpers, metric-order validation, request parsing and INI updates |
| `source/fps_monitor/web/index.html` | Settings web UI, live preview, visibility switches, draft/save/discard, metric ordering |
| `source/libonion_settings/include/onion/settings.hpp` | Settings structure, stable metric IDs, default order, normalization and serialization helper declarations |
| `source/libonion_settings/source/settings.cpp` | INI parsing, `parse_overlay_system_order()`, settings load/save and serialization |
| `source/shellui/include/overlay_scene.hpp` | `FrameTimeline`, estimated hitch-rate calculation, 60-second worst-frame window, raw render/scanout rate model, telemetry/readings types, scene model and `build_scene()` |
| `source/shellui/src/overlay_scene_renderer.cpp` | Reconciles scene rectangles/text into ShellUI UI2 widgets; `overlay_scene_apply()` and cleanup |
| `tests/host/scene_test.cpp` | Host-side scene geometry, visibility and metric-order tests |
| `tests/host/web_config_test.cpp` | Host-side settings API validation, parsing and JSON/config tests |

### Key functions and data flow

**Configuration and persistence**
- `fpsmon::web::valid_system_order()` checks that the supplied order contains each of the nine known metric IDs exactly once.
- `fpsmon::web::valid_value()` applies the setting-specific validation rules.
- `fpsmon::web::parse_updates()` parses and validates form-encoded updates.
- `fpsmon::web::apply_updates()` applies accepted values to the `[overlay]` section while preserving unrelated configuration lines/sections.
- `onion::parse_overlay_system_order()` parses the persisted comma-separated order into stable metric IDs and normalizes it.
- `onion::overlay_normalize_system_order()` drops invalid/duplicate IDs and appends missing IDs.
- `onion::overlay_system_order_name()` serializes the normalized order as comma-separated names.
- `onion::settings_load()`, `onion::settings_load_file()`, `onion::settings_save_file()`, `onion::settings_serialize()` and `onion::settings_save()` handle configuration load, serialization and persistence.

**Web settings UI**
- `api()` communicates with the local `/api/config` endpoint.
- `load()` retrieves current settings from the console.
- `normalizedOrder()` makes the browser-side order complete and unique.
- `moveMetric()` moves one metric up/down in the draft sequence.
- `renderMetricOrder()` renders the reorder controls and the visible/hidden state.
- The Save action posts changed settings; Discard restores the saved snapshot. The master enable switch is applied immediately.

**Sampling and rendering**
- `sample_system()` obtains independent hardware/network readings and their validity flags.
- `scene_render()` maps `onion::Settings` to `scene::Options`, then calls `scene::build_scene()` and `overlay_scene_apply()`.
- `scene::build_scene()` generates the declarative scene and applies the normalized system-metric order to compact and panel layouts.
- `overlay_scene_apply()` reconciles the scene into UI2 widgets; `overlay_scene_remove_all()` removes cached widgets and releases their GC handles.
- `OnRender_Hook()` drives periodic sampling/render work and calls `overlay_reload_settings()`.
- `overlay_reload_settings()` reloads settings when the configuration file's modification time changes; `load_settings()` applies the new settings and layout.

## Startup readiness and injection supervision

The host watchdog now requires a stable active game process before it dispatches the ShellUI renderer injection. This avoids touching the ShellUI renderer while the console is still at the home screen or while a game session is changing.

The readiness sequence is deliberately conservative:

1. Wait for the existing 120-second boot settle period and the existing ShellUI settle period.
2. Resolve the unique foreground BigApp main process.
3. Require the same process PID, app ID and process-start generation across **three consecutive one-second observations**.
4. Wait for the existing ShellUI trophy SPRX readiness checks.
5. Revalidate that the same game process is still active after the ShellUI readiness wait.
6. Only then dispatch the overlay ELF into the current ShellUI PID.

If the game closes, becomes ambiguous, or changes identity during readiness, the candidate is reset and injection is deferred. This gate does not add a game-process hook, sampler, thread or renderer heartbeat. Existing injection retry limits, ShellUI readiness checks and PID-specific crash accounting remain in place.

**On-console validation:** after this change, the user reported successful startup and overlay injection across multiple full console restarts. The supplied log shows the candidate being observed, the stable-game gate opening, the ShellUI module starting, Mono attaching, the game scene resolving, the hook installing and the overlay reaching its online state. This is positive repeated smoke-test evidence, not proof for every firmware or every startup condition.

## Build and tests

### Requirements
- A full PS5 Payload SDK (the CI workflow currently downloads SDK v0.43).
- `prospero-cmake` and the SDK's Prospero compiler/linker toolchain.
- CMake, Ninja, Python 3 and a C++20 host compiler.

### Host tests (no PS5 SDK required)
```bash
# Run the settings-web helper tests and scene/layout tests
bash upstream/fps-monitor-panel/scripts/test.sh
```

The script compiles with C++20, `-Wall` and `-Werror`. It runs:
- `tests/host/web_config_test.cpp` for validation, URL/form decoding, update parsing, configuration updates and JSON serialization.
- `tests/host/fps_formula_test.cpp` for scanout-ahead selection, normal render-rate preservation, the 1.25× threshold, existing multi-pass behavior and scanout fallback.
- `tests/host/scene_test.cpp` for scene helpers, metric visibility/order, rolling hitch-rate and worst-frame calculations, layouts and generated render cases.

Optional SVG/PNG render output (requires `rsvg-convert`):
```bash
bash upstream/fps-monitor-panel/scripts/test.sh --render
```

### PS5 payload build
```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk

# Release build; output goes to upstream/fps-monitor-panel/build/bin/
bash upstream/fps-monitor-panel/scripts/build.sh --release --jobs 8
```

Other supported script options include `--debug`, `--jobs N` and `--build-dir DIR`. The output is:
```text
upstream/fps-monitor-panel/build/bin/fps-monitor.elf
```

GitHub Actions runs the host tests, builds the standard payload and optional HUD-diagnostics payload, generates SHA-256 checksums, and uploads both ELF variants plus `config.ini.example`. A tagged or manually dispatched release publishes `fps-monitor.elf`, `fps-monitor-perf.elf`, `SHA256SUMS.txt`, and `config.ini.example`. The diagnostics variant is intended for profiling/debugging, not as the default everyday payload.

## Validation status and known limitations

- Host tests cover the portable settings and scene-building logic; they do not execute ShellUI or firmware kernel APIs.
- The frame-generation FPS path has passed host formula tests and user-reported hardware checks with PS5-MVFG and LPZ-Framegen. Safe Mode has passed CI and user-reported PS5 smoke testing; this is not exhaustive compatibility or kernel-panic testing.
- Raw render/scanout counter-rate telemetry and independent visibility controls passed CI, including the PS5 SDK build. The merged build was also tested successfully by the user before this release. Render telemetry is intentionally unavailable in frame-generation Safe Mode when AGC sampling is skipped.
- The active-game readiness gate has passed CI and repeated user-reported full-restart smoke tests. It delays ShellUI injection until the same foreground game process is observed consistently; it does not prove that every possible ShellUI lifecycle race is eliminated.
- A successful PS5 cross-build proves compilation/linking, not that a metric's kernel symbol, sensor selector, units or interpretation is valid on every firmware.
- GPU temperature is the SoC sensor-0 value currently displayed in the GPU section.
- GPU power is the GPU core rail and must not be described as GPU utilization.
- SoC power is a separate sum across eight rails. The raw layout is community-sourced and needs console-side verification.
- VRAM page-table selector/type and units need hardware confirmation.
- Fan duty depends on resolution of `sceKernelGetCurrentFanDuty`.
- The settings page/API is intended for the local network and has no password authentication; do not expose its port to an untrusted network.

## Attribution and licensing

This repository adopts **GPL-3.0-or-later** for the integrated upstream foundation. Preserve original copyright and license notices in imported source files.

- [Project license](LICENSE)
- [Upstream license](upstream/fps-monitor-panel/LICENSE)
- [Upstream third-party notices](upstream/fps-monitor-panel/THIRD_PARTY_NOTICES.md)
- [Original upstream project](https://github.com/rawalakshay/fps-monitor-panel)
