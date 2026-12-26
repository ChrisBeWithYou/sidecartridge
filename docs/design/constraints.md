# Design constraints

Every control scheme and screen design must work within these limits.

## Inputs we can rely on

| Input | Notes |
|---|---|
| D-pad | 4 directions. Diagonals are unreliable, never require them. |
| 4 face buttons | Named by position: North, East, South, West. Printed letters differ between devices, so docs and UI hints use positions or icons. |
| 4 shoulder buttons | L1, L2, R1, R2. On clamshell models all four sit in one row along the back edge; on slab models they are stacked. Taps are fine everywhere. Long holds of L2/R2 are tiring on the single-row layout. |
| Start, Select | Small, centre or lower face. Slow to reach, fine for transport and modifiers held briefly. |

## Inputs we cannot rely on

- Menu / function button: often owned by the firmware as a hotkey. Non-critical use only.
- Volume and power buttons: system-owned.
- Analog sticks: present on some models only. Optional enhancements, never required.
- Touch, keyboard, mouse, microphone, motion: not available.

## Hands

- Two-handed grip. Left thumb on the D-pad, right thumb on the face buttons, index
  fingers on the shoulders.
- The right thumb can roll across two adjacent face buttons, but pressing opposite
  buttons (North+South, East+West) together is awkward.
- Clamshell models are also used resting on a table, which makes shoulder buttons harder
  to reach.

## Screen

- 3.5 inch, 640x480 on the main target. Others: 720x480, 720x720.
- The UI is drawn at the screen's native resolution, 640x480 on the main target, never
  scaled up from a smaller image. Layout uses a 40x30 grid of 16-pixel cells. The exception is a
  TV or monitor of at least twice that, 1280x960 and up: everything is drawn two or four times as
  large, in whole numbers.
- Larger screens get more cells (45x30 at 720x480, 45x45 at 720x720), not stretching.
  A picture is never wider than 16:9 or taller than square; bars fill the rest.
- A TV may cut off the edges. `edge_margin` keeps the picture inside; it is off by default.
- Text uses bitmap fonts prepared at build time in two or three sizes. No font rendering
  library on the device.
- The pixel looks (8-bit, 16-bit, 6581-style) stay on their pixel grid: no anti-aliased vector
  drawing. The 6581-style one also keeps to a fixed palette of 16 colours. The modern look of the
  wavetable cartridge uses blended edges and light on purpose, made of vertex colours in the one
  batch, never of textures or shaders.
- No pointer. Focus is always a cursor or a highlighted element.

## Reserved by the platform

- Select + Start is the exit combination PortMaster's input helper assigns on most devices
  (it varies by device). It closes the app there. Tested
  2026-12-23 on an H700 handheld running Knulli, in one installed port: Select + Start did
  nothing and Function + Start exited.
  Decided 2026-12-24: the app no longer exits on Select + Start, because Function + Start
  exits on the test device, and the combination is free for a feature. A feature placed
  there must be harmless to lose, since on a firmware where the input helper keeps
  Select + Start as its exit, the app closes instead. The app handles Function + Start as
  exit itself.
- Function (Menu) + Start belongs to the firmware: on Knulli a tap quits emulated games and a
  5-second hold force-quits any application. No feature may use the Function button.

## Timing

- Button-to-sound latency is an estimated 20 to 40 ms. Good for sequencing and chord
  triggering, marginal for fast melodic playing.
- Buttons are digital: no velocity, no pressure.

## Rules already agreed

- No input may need more than 2 buttons at once.
- Every destructive action can be undone.
- Visual effects never cover the editing area and can be turned down.
- The default home screen is a chord and progression grid; a tracker-style view is for
  detail editing.
