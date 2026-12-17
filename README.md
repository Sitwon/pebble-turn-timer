# Turn Timer

A minimalist chess-clock for Pebble that counts **up**. Two players alternate turns;
each player's cumulative time is tracked separately from zero, with no time limit.

Targets **all** Pebble platforms: Pebble Classic (aplite), Pebble Time (basalt),
Pebble Time Round (chalk), Pebble 2 (diorite), Pebble 2 Duo (flint), Pebble Time 2
(emery), and Pebble Round 2 (gabbro). Written in C.

## The screen

Nothing but two clocks — one per half of the screen, strictly black & white on every
device. The active clock is inverted (black fill, white digits) with a border around
its half. A tiny message band at the screen midline appears only when idle, paused, or
confirming a reset.

```
┌──────────────┐
│██████████████│
│█  0:12:34  █ │  ← active: inverted + framed
│██████████████│
├──────────────┤
│              │
│   0:03:02    │  ← inactive: plain
│              │
└──────────────┘
```

## Controls

| Press | Effect |
|---|---|
| UP / DOWN (idle) | Start the clock assigned to that button (default reversed: UP starts top, DOWN starts bottom). The idle screen shows the current assignment |
| UP / DOWN (running) | End the assigned player's turn → other clock runs; the watch vibrates |
| SELECT tap | Pause / resume |
| SELECT hold (idle only) | Flip the button mapping (reversed ↔ classic); persisted |
| BACK | Idle: exit · otherwise: reset-confirm overlay (BACK again resets, SELECT cancels) |
| BACK (hold) | Exit the app (always) |

Pressing the button assigned to the clock that's already running does nothing —
stray presses during play are harmless, like a physical chess clock.

## Sessions

Time is wall-clock anchored, so elapsed time stays accurate across turn switches,
pauses, app exit, and reboots. Leaving the app mid-game keeps the session; the next
launch resumes automatically:

- **Paused session** → resumes paused, never expires.
- **Running session (within 24h)** → resumes running; the full wall-clock gap counts,
  like a physical clock left running.
- **Running session (>24h gap)** → discarded; fresh start.
- **Mid-game reset** → BACK opens a confirm prompt; the active clock keeps counting
  underneath until you confirm or cancel.

## Building

Requires the [Pebble toolchain](https://developer.repebble.com/):

```sh
pebble build                                # builds all 7 platforms
pebble install --emulator emery             # try it in the emulator
pebble screenshot --no-open --emulator emery
```

See `PLAN.md` for the implementation plan and `REQUIREMENTS.md` for the full
requirements (v1.1).

## License

[MIT](LICENSE) © Ben Mendis
