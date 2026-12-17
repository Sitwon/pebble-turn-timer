# Turn Timer — Implementation Plan

Implements REQUIREMENTS.md (v1.1). Pebble watchapp in C, all seven platforms.

## File structure

```
pebble-turn-timer/
├── package.json        # watchapp (watchface: false), targetPlatforms: all 7
├── wscript             # stock skill template (no worker, no pkjs)
├── src/c/main.c        # everything (~350 lines)
├── resources/          # empty until icon generation (Step 5)
├── REQUIREMENTS.md     # requirements (this repo)
└── PLAN.md             # this file
```

UUID generated with the skill's `generate_uuid.py`.

## Step 1 — Scaffold

- `package.json`: `"watchapp": {"watchface": false}`,
  `targetPlatforms: ["aplite","basalt","chalk","diorite","emery","flint","gabbro"]`,
  `sdkVersion: "3"`, empty `resources.media` (icon added in Step 5).
- Stock `wscript` from the pebble-watchface skill template.

## Step 2 — Core logic (`src/c/main.c`)

**State** (statics, no heap):
- `s_player_seconds[2]` (uint32) — folded totals, top/bottom
- `s_active` (0/1 or none) — whose clock runs
- `s_running` (bool), `s_reset_confirm` (bool, ephemeral — never persisted)
- `s_turn_start` (time_t) — wall anchor of the current turn
- `s_up_ends_top` (bool, persisted) — button mapping flag

**Elapsed computation**: while running, displayed active total =
`s_player_seconds[s_active] + (time(NULL) - s_turn_start)`.
- Turn switch/start: fold elapsed into the (newly ended) player, flip `s_active`
  through the mapping flag, reset `s_turn_start = now`, `vibes_short_pulse()`.
- Pause: fold elapsed in, clear `s_running`.
- Resume: set `s_turn_start = now`, set `s_running`.
- Self-button press (button assigned to running player): complete no-op.

**Time update**: `tick_timer_service_subscribe(SECOND_UNIT, handler)` subscribed in
window appear, unsubscribed in window disappear; handler calls `layer_mark_dirty()`
only when running and not in a redraw-free state.

**Clicks** via `window_set_click_config_provider`:
- UP/DOWN handlers resolve target player through `s_up_ends_top`; no-op when the
  assigned player is already running, when paused, or in reset-confirm.
- SELECT tap: pause/resume; cancels reset-confirm overlay when open.
- SELECT long-press: only on idle — flips `s_up_ends_top`, persists it, vibrates.
- BACK single: idle → exit (`exit_reason_set(APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY)`);
  running/paused → toggle reset-confirm overlay; reset-confirm → reset
  (zero totals, `persist_delete` keys, vibrate once, back to idle).

**Persistence** (keys: TOP_SECS, BOTTOM_SECS, ACTIVE, RUNNING, TURN_START, UP_ENDS_TOP):
written on window disappear and on turn switch / pause / reset / mapping flip —
never per second. On window load:
- Running session and `(now - s_turn_start) <= 24h` → fold delta in, resume running.
- Running session and gap >24h → stale: `persist_delete` all, start idle.
- Paused session → restore paused (never stale, any age).
- Nothing valid → idle.

**UI**: single Window; custom `LayerUpdateProc` draws two full-width half-screen bars
(strict `GColorBlack`/`GColorWhite` on all platforms):
- Active half: black fill, white digits, white border inset ~4px inside the fill
  (round platforms: verify border legibility after bezel clipping; fallback =
  inversion only via `PBL_IF_ROUND_ELSE`).
- Inactive half: plain black digits on white.
- Seam band at exact midline: idle hint / "PAUSED" / reset prompt; empty while running.
- Fonts: system fonts only; large bold on chalk/emery/gabbro, smaller on 144×168,
  chosen at window load with a `graphics_text_layout_get_content_size` check for the
  8-glyph worst case ("12:34:56"), one-size fallback if it doesn't fit.

Standard `init/deinit/main` + `app_event_loop()`; everything destroyed in unload;
NULL checks before use.

## Step 3 — Build

- `pebble build` compiles all 7 platforms in one pass; fix per-platform issues.
- Verify `build/*.pbw` exists.

## Step 4 — Emulator testing + visual verification

Start log capture before install (background `pebble logs > pebble-logs.txt`, per the
skill recipe). Then:

1. `pebble screenshot --no-open --all-platforms` — Read every PNG; check crop/position
   on all 7 (especially round bezels on chalk/gabbro, seam-text fit and font fit on
   144×168). Apply the skill's full visual checklist.
2. Interaction script (emery for color rendering, diorite for B&W), using
   `pebble emu-button click/long`:
   - DOWN from idle → top clock starts (reversed default mapping), vibration logged.
   - UP while top runs → no-op (screenshot unchanged).
   - UP → switch to bottom; totals swapped correctly; highlight + border moved.
   - SELECT tap → "PAUSED" at seam; screenshot 2× a few seconds apart proves frozen.
   - SELECT tap again → resumes with correct wall-anchored total.
   - BACK once → reset prompt; SELECT → back to exact prior state.
   - BACK, BACK → reset: both 0:00:00, idle hint, vibration.
   - Hold SELECT on idle → mapping flips (verify by starting a clock), relaunch →
     mapping persisted.
   - Resume test: start a run, long-press BACK to exit, relaunch → wall-clock delta
     folded into the active player.
   - Stale test: install a >24h TURN_START persist (or verify code path via logs) →
     fresh idle start.
3. `pebble kill && pebble wipe` on any wedged emulator state, then reinstall.
4. Read `pebble-logs.txt`; no APP_LOG errors or crashes.

## Step 5 — Assets

- `create_app_icons.py` → `icon_80x80.png` / `icon_144x144.png`; reference in
  `resources.media`.
- Preview GIF via `create_preview_gif.py` (only targeted-platform emulators running).

## Step 6 — Deliver

- Report `build/pebble-turn-timer.pbw`, verified per-platform screenshots, install
  commands (`pebble install --emulator <platform>`, `pebble install --cloudpebble`),
  offer optional `pebble publish`.
