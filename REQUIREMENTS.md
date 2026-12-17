# Turn Timer — Requirements (v1.1)

## Overview

A minimalist Pebble **watchapp** that works like a chess clock counting **up** from zero.
Two players alternate turns; each player's cumulative elapsed time is tracked separately.

Target platforms: **all seven** — aplite, basalt, chalk, diorite, emery, flint, gabbro.
Language: **C** (Alloy does not support aplite/diorite/flint/basalt).

## 1. Timer model

1. **Two clocks, top and bottom.** With no labels, players are "top" and "bottom"
   (Player 1 = top, Player 2 = bottom — internal only).
2. **Count-up from zero**, no time limit. Exactly one clock runs at a time once started.
3. **Resolution: H:MM:SS** with seconds, updating once per second while running
   (the explicitly requested case justifying `SECOND_UNIT` ticking; no redraws while
   paused/idle).
4. **Accuracy: wall-clock anchored.** Elapsed time derives from `time(NULL)` deltas
   (`s_turn_start`), never from counting timer ticks — immune to AppTimer drift and to
   gaps while the app is closed or the watch rebooted.

## 2. Buttons and states

5. **UP** = hand the turn to the player assigned to UP (ending the other player's
   turn); **DOWN** = hand the turn to the player assigned to DOWN (assignments per
   req 23). On every actual switch/start: the
   active player changes and the watch vibrates once (`vibes_short_pulse`).
6. **SELECT** (tap) = pause/resume only. Pausing folds the current elapsed into the
   active total; resuming re-anchors `s_turn_start`. SELECT tap does nothing while idle.
7. **BACK (single press)**:
   - **Idle → exits the app** (nothing to reset; `exit_reason_set(APP_EXIT_ACTION_PERFORMED_SUCCESSFULLY)`
     returns to the watchface).
   - **Running/paused → opens reset-confirm.** This is a *pure overlay flag*: no time
     folding, no freezing — the active clock keeps counting underneath (it is about to
     be discarded anyway, and cancel must return to the exact previous state).
   - **Reset-confirm → resets**: both totals to 0, no active player, session state
     deleted from persist, screen returns to idle.
8. **SELECT while in reset-confirm cancels** the overlay and restores the exact prior
   state (running stays running with its original anchor, paused stays paused). No extra
   resume press needed.
9. **BACK long-press**: system behavior, not overridable — always exits the app.
   Non-destructive because state persists on exit.
10. **Full truth table** (P(UP) = the player UP is assigned to per the current mapping;
    P(DOWN) = the other):

| State | UP | DOWN | SELECT tap | SELECT hold (idle only) | BACK single | BACK long |
|---|---|---|---|---|---|---|
| Idle | start P(UP) | start P(DOWN) | no-op | flip mapping + vibrate | exit app | exit app |
| P(UP) running | no-op | switch to P(DOWN) (vibrate) | pause | no-op | reset-confirm | exit app |
| P(DOWN) running | switch to P(UP) (vibrate) | no-op | pause | no-op | reset-confirm | exit app |
| Paused | no-op | no-op | resume | no-op | reset-confirm | exit app |
| Reset-confirm | no-op | no-op | cancel overlay | no-op | reset → idle | exit app |

11. **Self-button no-op rule**: pressing the button assigned to the currently running
    player does nothing — no fold, no anchor reset, no vibration, no redraw (matches
    physical chess-clock behavior; stray presses during play are common and must be
    harmless).

## 3. Persistence and resume

12. **Persisted keys** (`persist_*`): top total (uint32 s), bottom total (uint32 s),
    active player (or none), running/paused flag, `s_turn_start` wall timestamp when
    running, button-mapping flag.
13. **Write points**: window disappear, and every significant event (turn switch, pause,
    reset, mapping flip) — never per second. Persisting while running is self-consistent:
    on turn switch the *new* anchor and the folded totals are written, so a crash without
    the disappear write still resumes correctly from the last anchor.
14. **Stale rule**: a persisted *running* session resumed after a wall-clock gap >24h is
    stale → discard entirely (both totals) → start fresh in idle.
15. **No session is lost by exit within 24h.** All exit paths (BACK idle-exit,
    long-press exit, app switch, reboot) preserve the session. The single exception is
    the deliberate staleness rule above. A *paused* session has no gap to credit and is
    **never** discarded, regardless of age.
16. **Auto-resume on launch**: a persisted *paused* session restores paused with its
    totals. A persisted *running* session within the 24h window folds in the full
    wall-clock delta since exit (matches a physical chess clock left running).

    *Accepted trade-off*: a game left running-unattended overnight **while the app stays
    open** keeps counting (~+14h to the active player); the same overnight gap after a
    reboot wipes the session. Documented behavior, chosen deliberately.

## 4. Display (minimalist, strict B&W)

17. **Two clocks only** — no title, no player labels, no status line while running. The
    screen contains nothing but two `H:MM:SS` times: top half and bottom half.
18. **Strict black & white on all platforms**, including color hardware — only
    `GColorBlack`/`GColorWhite`, one code path everywhere.
19. **Active indicator**: the active half is inverted (black fill, white digits)
    **plus a white border inset ~4px inside the fill** framing that half.
20. **Inactive half**: plain black digits on white, untouched.
21. **Seam messages**: the only other text ever shown — a small band at the exact
    vertical midline:
    - Idle: "UP or DOWN to start · hold SELECT to flip buttons"
    - Paused: "PAUSED"
    - Reset-confirm: reset prompt ("BACK again = reset, SELECT = cancel")
    - Running: nothing (seam empty)
22. **Platform adaptation**: all geometry from `layer_get_bounds()`; system fonts only
    (no custom resources). Large bold font on big screens (chalk 180×180, emery 200×228,
    gabbro 260×260), smaller on 144×168 platforms, with a measured-width check for the
    8-glyph worst case ("12:34:56") falling back one size if needed. Full-half centering
    keeps digits inside round bezels naturally.

## 5. Button layout setting

23. **Configurable button mapping** via one persisted flag (`s_up_ends_top`):
    - **Reversed (default)**: UP ends the *bottom* player's turn; DOWN ends the *top*
      player's turn.
    - **Classic**: UP ends the *top* player's turn; DOWN ends the *bottom* player's turn.
24. **Toggle gesture: hold SELECT on the idle screen** (~2s long-press) flips the
    mapping, writes the flag to persist, and vibrates once to confirm. Only available on
    idle — mid-session the hold does nothing (reset and mapping changes never happen by
    accident during play).
25. **Discoverability**: the idle seam shows the *effective* button assignment, three
    lines ("UP: top clock / DOWN: bottom clock / hold SELECT: flip"), with the first
    two lines swapping per the current mapping (req 23) — self-verifying on flip and
    correct on relaunch from the persisted flag. This is the only place the setting is
    advertised (minimalist screens stay clean once running).
26. **Generalized no-op rule**: pressing the button assigned to the currently running
    player does nothing. From idle, pressing UP/DOWN starts the player that button is
    assigned to.

## 6. Ephemeral UI state

27. **Reset-confirm overlay is ephemeral** — never persisted. Exit/reboot while the
    prompt is showing resumes the underlying running/paused session directly, with no
    prompt on relaunch.
28. **Idle hint shows the effective mapping, not the mode name** — the seam states
    which clock each button starts (req 25); the "reversed"/"classic" labels are
    internal and never shown.

## 7. Vibration

29. **Vibration on reset** — one short pulse when the reset lands (feedback without
    reading the screen).
    (Also: one pulse on every turn switch/start per req 5; one pulse on mapping flip per
    req 24. No other vibration.)

## 8. Non-goals

No Clay/settings page, no player names, no menu screens, no background worker, no App
Glances, no networking, no color anywhere. One Window, one C file.

## 9. Non-functional

- **Battery**: sub-second redraws only while a clock runs and the app is open; none
  while paused/idle/backgrounded.
- **Memory**: fits aplite's 24 KB limit trivially (no resources, no heap churn).
- **Assets**: app icons generated from screenshots; preview GIF optional.

## 10. Known deferred items (verify via screenshots)

- **Round bezels (chalk/gabbro)**: full-width halves and their inset border clip at the
  bezel; centered digits stay safe. Verify the border still *reads* as a border after
  clipping — fallback: inversion only, no border on round platforms
  (one `PBL_IF_ROUND_ELSE`).
- **Seam text fit on 144px screens**: expect two-line small-font wrap or shortened text.
- **Font-fit fallback** for "12:34:56" (8 glyphs) on 144px.
