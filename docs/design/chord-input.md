# Chord input on the Chords screen

Status: proposal, to be frozen after the device tests in section 9.
Respects `constraints.md`: at most two buttons at once, no diagonals, no Function button,
Menu + Start exits, every edit undoable.

**The rule.** The right thumb picks the chord and the left hand changes it. Hold L2 for the
layer below (the second bank on the face buttons, the next choice on the D-pad). Hold Select
for the alternate (the borrowed chord). A direction always means the same part of a chord:
Up = seventh, Down = suspension, Left = ninth, Right = dominant.

## 1. Button map

The button you press second does the action. The button you hold first is the modifier.
The one exception is the face-first window in section 3.

| Input | Chords screen |
|---|---|
| South / West / East / North (tap) | Place a chord from the active bank (section 2). Sounds at once when stopped. |
| D-pad tap (released alone in under 250 ms) | Move the cursor. Left/Right: one slot. Up/Down: jump 8 slots (one row), over the edge of the page to the other one. |
| D-pad held alone (250 ms or more) | Preview only: the hint bar shows the four coloured results. Releasing does nothing. |
| Direction + face | Place the chord with that direction's first colour. |
| L2 tap | Lock or unlock bank B. |
| L2 + face | Place one chord from the other bank, without changing the lock. |
| L2 + direction | Step that direction's choice on the chord under the cursor. |
| L2 + R2 | Delete the chord under the cursor. The chords after it move up one slot. |
| Select tap | Open the detail view on the cursor slot. |
| Select + face | Place the alternate (borrowed) chord for that button. |
| Select + R2 | Redo. |
| R2 tap | Undo. Fires on press. |
| L1 / R1 tap | Previous / next sound engine (already agreed). Undoable. |
| Start tap | Play / stop. |
| Select + Start | Not an exit any more (Menu + Start exits). Free for a feature; see constraints.md for the firmware caveat. |
| Function + anything | Never used. |
| Unassigned | Select + direction, Select + L1/R1/L2, L1 or R1 with anything, R2 as a modifier, Start with anything else, two face buttons, two directions. |

What each direction does:

| Direction | Part | Held while placing gives | L2 + direction steps through |
|---|---|---|---|
| Up | seventh | the diatonic seventh (maj7, 7, m7, m7b5) | none, diatonic 7th, 6th (m6 on minor, dim7 on a diminished triad), none. Any other seventh goes to none. |
| Down | suspension | sus4 | as stated, sus4, sus2, power, as stated |
| Left | ninth | the 9 chord: keeps a seventh that is already there, or adds the diatonic one | 9, add9, no ninth (the seventh goes back to what it was before the first step) |
| Right | dominant | a dominant 7 on that root (a sus chord stays sus, so 7sus4) | as stated, dominant 7, tritone substitute, as stated |

On a power chord, Up, Left and Right are dimmed. Step Down to leave power first.

## 2. Reaching the seven degrees and fourteen types

The face buttons are tied to degrees in every mode, so muscle memory carries across keys.

| | South | West | East | North |
|---|---|---|---|---|
| Bank A | 1 | 4 | 5 | 6 |
| Bank B | 2 | 7 | 3 | the eighth slot (a shortcut, section 6) |

In a major key: Bank A is I, IV, V, vi and Bank B is ii, vii dim, iii, bVII. Chords are stored
as degree plus accidental, with auto quality and auto seventh, so changing the key or mode
re-spells every slot.

| Type | Path (C major unless noted) | Actions |
|---|---|---|
| major, minor, diminished | Bare face for diatonic chords. Select + face for the flipped quality. | 1 |
| sus4 | Down + face | 1 |
| sus2 | Down + face, then L2 + Down | 2 |
| power | Down + face, then L2 + Down twice | 3 |
| maj7, 7, m7 | Up + face (I, IV / V / ii, iii, vi) | 1 |
| dominant 7 on any degree | Right + face (secondary dominant) | 1 |
| m7b5 | L2 + West (vii dim), then L2 + Up | 2 |
| dim7 | as m7b5, then L2 + Up once more | 3 |
| 7sus4 | Down + East, then L2 + Up | 2 |
| 6, m6 | Up + face, then L2 + Up | 2 |
| ninth flag | Left + face (maj9, 9, m9). add9 is L2 + Left on a triad, pressed twice. | 1 |

Counted from an empty loop, cursor on slot 1, bank A unlocked. An action is one press,
including the modifier when one is held. Down counts every button press.

| Loop | Inputs | Actions | Down |
|---|---|---|---|
| I-V-vi-IV | S, E, N, W | 4 | 4 |
| ii7-V7-Imaj7-vi7 | hold L2: S, Up; then Up+E, Up+S, Up+N | 5 | 9 |
| i-bVI-bIII-bVII (minor) | S, N, hold L2: E, W | 4 | 5 |
| I-IV-iv-I | S, W, Sel+W, S | 4 | 5 |
| I-I7-IV-iv | S, Right+S, W, Sel+W | 4 | 6 |
| Imaj9-vi9-ii9-V9sus | Left+S, Left+N, hold L2: S, Left; Left+E, L2+Down | 6 | 11 |
| i-bII-i-V major (minor) | S, L2+N, S, Sel+E | 4 | 7 |
| i7 x3, then planed up a half step | Up+S four times; Select, West+Up, Select (detail view) | 7 | 12 |

## 3. Placing versus editing

**Cursor model.** There is one cursor. After you place a chord, the cursor stays on that
chord and shows an advance arrow. L2 + direction now edits that chord, and the next chord goes
in the following slot, overwriting whatever is there. If you move the cursor yourself, the
arrow goes away and the next chord replaces the one under the cursor. The cursor can go at
most one slot past the last chord, so a loop never has gaps. The loop length is the last
filled slot. A new chord is as long as the one before it, the first one is a bar; a chord that is
replaced keeps its length.

**Pages.** A loop has up to 32 slots, shown sixteen at a time in two rows of eight. The page is the
one the cursor is on: moving over its edge or placing chord 17 turns it, the chord that plays never
does. The second row of a page appears when its first is full. Above 16 chords two tabs, 1-16 and
17-32, stand over the slot's number; the one with the chord that sounds has a beating line.

**Telling a tap from a held colour.** Inputs may be read only once every 16 ms (one poll), so
every window below is a whole number of polls.

- The D-pad acts on release. If the direction is released alone within 250 ms (16 polls),
  the cursor moves. If it is held for 250 ms or more, it only previews, and releasing does
  nothing. There is no auto-repeat: the row jump reaches any of the 32 slots in a few presses.
- If a face button is pressed while a direction is down, that is a coloured placement. The
  direction is used up and never moves the cursor.
- Face-first window: if the direction arrives in the same poll as the face button or up to
  3 polls (48 ms) later, the bare chord just placed is upgraded to the coloured one. This is
  one undo step, and the chord re-attacks once. A direction that arrives later while a face
  button is still held is ignored.
- A direction pressed while L2 is held edits at once, on press. A direction pressed while
  Select is held is ignored.
- Taps of L2 and Select count only if released within 250 ms with no other button pressed.
  A face press under a held modifier acts at once, so modifiers never delay placing.

**Colouring a chord that is already placed.** Put the cursor on it and use L2 + direction.
This steps one part of the chord and keeps everything else, including a borrowed root.
Re-placing with direction + face also works, but it restates the chord.

## 4. Hint bar (bottom two rows, real symbols, C major examples)

| State | Row 1 (face buttons) | Row 2 |
|---|---|---|
| At rest | `S C  W F  E G  N Am` + bank and key | `hold dir colour  L2 bank B/edit  Sel alt  tap Sel detail  R2 undo` |
| Up held | `S Cmaj7  W Fmaj7  E G7  N Am7` | `sevenths` (from 250 ms: `release: no move`) |
| Right held | `S C7  W F7  E G7  N A7` | `leads to F  Bb  C  Dm` |
| Down / Left held | `Csus4 Fsus4 Gsus4 Asus4` / `Cmaj9 Fmaj9 G9 Am9` | name of the colour |
| L2 held | Bank B: `S Dm  W Bdim  E Em  N Bb` | Next step on the cursor chord: `Up Am7  Down Asus4  Left Am9  Right A7  R2 delete` |
| Select held | Alternates: `S Cm  W Fm  E Gm  N Ab` | `borrowed from C minor  R2 redo  release: detail` |

Dimmed entries mean "no change here", for example an alternate that matches the diatonic
chord. The slot itself always shows the stated symbol, plus a small "sounds as" line when a
part's richness adds notes.

## 5. Detail view only

- Augmented, minor-major 7th, maj7#11, altered tensions (b9, #9, #11, 13, b13), omit5.
- Non-diatonic roots beyond the alternates, the eighth slot and the tritone substitute, for
  example a passing dim7 on #iv.
- Bass and slash chords (bass field), richness and the other voicing settings.
- **APPROACH** is a per-step field: off; slide (in from a half step below, during the
  previous step's last eighth note); or lead (this chord's dominant 7 on the previous step's
  last beat). It describes how a chord arrives in time, not what the chord is, so it stays
  off the Chords screen.
- **SHAPE LOCK** is a per-step flag: the step reuses the previous step's exact voicing shape,
  moved by the root distance, instead of voice leading. West + Up/Down moves the step's root
  a half step and sets the flag, which is planing in one press. The symbol follows the root,
  for example Cm7 becomes Dbm7.
- Insert, duplicate, and slot length: a 16th, an 8th, a beat, half a bar, 1, 2, 4, 8, 16 and 32
  bars. Any other length, from a file or a halved loop, is shown exactly (3/16, 6 beats) and is one
  more stop while it is being changed. The steps end at both ends.
- **BARS**, the third field of the KEY and MODE line: the length of the whole loop. South + Up
  makes every chord twice as long, South + Down half. It is exact or it is not done: a chord with an
  odd number of 16ths refuses the half and is named. Pushes stay as they are, so the other way always
  gives back what there was. One press is one undo step.
- **FORM**, the fourth field of that line: NONE, AABA, ABAB, AAB, AB, ABAC, AABB, ABC, or the letters of one made by hand.
  A loop without a form becomes A and is written out for every part, B and C too, to be written over; where
  that would pass 32 bars or 32 chords, a loop that already has the length of the form gets its marks where it
  stands, and else the form is passed over. With a form there already, each letter is its first statement and a letter
  that is new begins as A. All steps in a run start from the chords before the run, so NONE after it leads
  back to them, and the run is one undo step. East is NONE at once.
- **PART**, the last column: a part starts at this chord, A, B or C. Only where a bar starts, 2 bars or more to a part, 8
  parts at most. The first chord becomes A with the first mark. An edit may break a form (a part inside a bar,
  a loop that is no longer whole bars): the marks stay, faint on the slots, a line says what is wrong, and the band
  plays without a form until it is put right.
- **Select + North** copies the part the cursor is in over the others of its letter: chords, lengths, pushes and top
  notes, one undo step. Otherwise a change in one A changes only that A; the letter of one that is not as the first
  has a prime.

Open the detail view by tapping Select. It opens on the cursor slot. Tap Select again to leave,
with the cursor on the last edited slot. Inside it, the D-pad moves between rows (slots) and
columns (root, triad, seventh, ninth, bass, approach, lock). Hold South and press Up/Down to
change a value. East tap resets a field to auto. R2, Select + R2, L2 + R2, Start, L1 and R1
work the same as on the Chords screen.

## 6. Minor keys and other modes

| Mode | Bank A (S W E N) | Bank B (S W E N) | Eighth slot | Select borrows from |
|---|---|---|---|---|
| Major | I IV V vi | ii vii dim, iii, bVII | bVII | natural minor |
| Minor | i iv v bVI | ii dim, bVII, bIII, bII | bII | major |
| Dorian | i IV v vi dim | ii bVII bIII bII | bII | major |
| Phrygian | i iv v dim, bVI | bII bvii bIII V | V major | major |
| Lydian | I, #iv dim, V, vi | II vii iii bVII | bVII | natural minor |
| Mixolydian | I IV v vi | ii bVII iii dim, iv | iv | natural minor |
| Harmonic minor | i iv V bVI | ii dim, vii dim, bIII aug, bII | bII | natural minor |
| Melodic minor | i IV V vi dim | ii, vii dim, bIII aug, bVII | bVII | natural minor |
| Locrian | i dim, iv, bV, bVI | bII bvii biii bVII | bVII | natural minor |

- Borrowing means the chord on the same degree in the parallel mode. Its auto seventh comes
  from that mode too, so a borrowed bVI gets maj7. In major, Select gives i, iv, v, bVI and
  (with bank B locked) ii dim, bVII, bIII.
- In harmonic minor, Select gives v and (with bank B locked) bVII and plain bIII. The other
  chords are the same in natural minor, so their alternates are dimmed. The loop i, bVII, bVI, V
  is South, then bank B's Select + West, then bank A's North and East.
- The eighth slot holds the borrowed chord that would otherwise need the bank lock plus
  Select. It has no alternate. In minor that chord is bII, because V major is already one
  action away (Select + East, or Right + East for V7).
- As the harmony model specifies, in minor the auto seventh on degree 5 is V7.
- If an alternate is the same chord as the diatonic one, it is dimmed and does nothing.

## 7. Undo, edge cases, playback

- One undo step each: a placement (including the face-first upgrade), a replacement, each
  L2 + direction step, a delete, an engine switch, and each detail-view change (repeated
  changes to the same field are merged). The bank lock is a view state and is not undoable.
- Undo puts the cursor back on the affected slot. The history holds 64 steps, preallocated
  on the main thread. Redo is lost when a new edit is made.
- Empty slot (the one past the end): faces place there. L2 + direction and L2 + R2 do
  nothing, and the hint says "nothing to edit". Undo with no history says "nothing to undo".
- The loop is 32 bars at most. A chord, a copy, a longer length or a doubling that would pass that is
  refused with "32 BARS IS THE MOST", and nothing changes. Replacing a chord is always possible.
- Full loop (slot 32 with the advance arrow): the chord is auditioned but not written, and
  the hint says "loop full: move the cursor to replace". Nothing is lost.
- Stopped: a placed chord sounds at once on the chord part, at the part's richness, for as
  long as the button is held (at least one beat).
- Playing: edits are written at once and heard when the playhead reaches the slot. An edit
  to the slot that is playing switches on the next beat. Decided: a chord placed
  while playing is also heard once on the next beat as an audition, so placing is never
  silent; the loop itself still changes only when the playhead reaches the slot. Undo follows the same timing.

## 8. Ergonomics

- No combination needs a thumb to cross from the D-pad side. D-pad + face uses both thumbs at
  home. L2 + direction is left index plus left thumb. Select + face moves the left thumb off
  the D-pad, which that combination does not need. Select + R2 is left thumb plus right
  index. L2 + R2 is both index fingers.
- Select + direction is deliberately unassigned, because one thumb would have to cross.
- No two face buttons together, so no opposite pairs.
- No long holds are required. The longest normal hold is L2 across two taps, under 1 s. A
  bank B session uses the L2 lock, which is a tap. The preview hold is optional.
- Clamshell resting on a table: shoulders are harder to reach. Daily loops 1, 3, 4, 5 and 7
  need L2 at most once per chord. Delete (L2 + R2) is rare.
- One-handed (setting, off by default): every modifier becomes a latch that lasts for one
  press.
  - Holding a direction for 250 ms then releasing arms that colour for the next placement
    (it clears after 2 s).
  - A Select tap arms the alternate. A Select double tap (within 300 ms) opens the detail
    view.
  - An L2 tap still locks the bank.
  - L2 + direction and L2 + R2 are not available one-handed. Use an armed colour and
    re-place, or use the detail view.

## 9. Risks and device tests

Risks: cursor moves on release feel laggy; legato overlap (the right thumb still holds the
last face button when the next direction lands; the 48 ms window limits the damage); users
miss that the advance arrow overwrites the next slot; Select sits in a different place on
each device; L2 holds tire on the single-row shoulder layout.

1. **Tap versus hold at a 16 ms poll.** 3 players, 50 cursor taps and 50 direction + face
   placements each, with input read every 16 ms. Pass: at most 1 misread per 100 actions,
   no player calls cursor movement "late", and at least 95% of face-first "together"
   presses get the colour, with no re-attack that a listener notices.
2. **The advance arrow.** New users enter a 4-chord loop, then fix chord 2. Pass: 4 of 5
   users finish with no unintended overwrite, or undo it within one press, without being
   told about the arrow.
3. **Reach on clamshell and slab.** Enter loops 2 and 6 five times each, on a table and in
   the hand. Pass: loop 2 in under 6 s after 10 minutes of practice, no Select + face
   misses above 5%, and no reported strain from L2 after 10 minutes.

## Decisions confirmed

Confirmed by the project owner on 2026-12-24:

- A chord placed during playback is auditioned on the next beat (section 7).
- Placing overwrites the following slot; it does not insert. Still device test 2.
- In minor keys the eighth slot of bank B is the flat-two chord. The major V is reached
  with Select + East, or Right + East for V7.
- L2 + R2 deletes, Select + R2 redoes, engine switches are undoable, and the one-handed
  latch mode exists but is off by default.

`chord-model.md` is the authority on harmony. It supports nine modes, all listed in section 6.
The fifth degree's automatic seventh is a dominant 7th in minor and dorian only; in phrygian
and mixolydian it follows the mode's own scale.

## 10. Rejected

- A, Select + direction for the second tier: a thumb must cross, and it cannot stack.
- A, Right = 6th: the secondary dominant is more frequent; the 6th is the second Up step.
- A, augmented on the Chords screen: not one of the fourteen types. Detail view.
- A, V major as the minor eighth slot: already one action (Select + East). bII took it.
- A, a separate dim7 cycle: dim7 is Up's 6th step on a diminished triad (same pitches).
- B, Down = borrow: borrowing changes which chord, so it belongs to a left-hand modifier.
  Down stays a colour (suspensions).
- B, L1/R1 + face: L1 and R1 already switch the engine.
- B, Right again for the tritone substitute: a placement must not depend on slot state.
  It is step 2 of L2 + Right.
- B, stacking by re-applying to a slot: ambiguous with placing a chord twice. L2 +
  direction gives an explicit target.
