# Chord model

Status: specification for the engine's chord data. It works with `chord-input.md`, which
covers the buttons, and `constraints.md`. All numbers are exact. Pitch classes (pc) are 0..11
with C = 0. Intervals are semitones above the chord root, reduced mod 12.

## 1. Purpose and the stated-versus-added rule

Each slot stores what the user stated: the root as a scale degree, the triad, the type of
seventh or sixth, any tensions they asked for, and the bass note. These tones are the chord's
identity, and its symbol is built only from them. Separately, each part has a RICHNESS level
from 0 (plain) to 4 (lush). Richness adds natural tensions and diatonic sevenths that suit the
chord's degree, the next chord and the pinned top note. Level 0 adds nothing at all: it sounds
exactly the stated tones. Richness never removes or changes a
stated identity tone, and it never changes the stored symbol. The UI shows the real symbol and,
when richness adds notes, a small "sounds as" line. Identity tones are the third, the sus tone,
the seventh or sixth, an altered fifth, stated tensions and the bass. The root and the perfect
fifth are not identity tones for voicing: the voicer may drop them (section 9.5).

## 2. Chord types

Triad intervals: maj 0 4 7, min 0 3 7, dim 0 3 6, aug 0 4 8, sus2 0 2 7, sus4 0 5 7,
power 0 7. Seventh field intervals: b7 = 10, maj7 = 11, 6 = 9, dim7 = 9.

| # | Type | Intervals | Suffix | triad | seventh | v1 |
|---|---|---|---|---|---|---|
| 1 | major | 0 4 7 | (none) | 0 maj | 0 none | yes |
| 2 | minor | 0 3 7 | m | 1 min | 0 none | yes |
| 3 | diminished | 0 3 6 | dim | 2 dim | 0 none | yes |
| 4 | sus2 | 0 2 7 | sus2 | 4 sus2 | 0 none | yes |
| 5 | sus4 | 0 5 7 | sus4 | 5 sus4 | 0 none | yes |
| 6 | power | 0 7 | 5 | 6 power | 0 none | yes |
| 7 | major 7th | 0 4 7 11 | maj7 | 0 maj | 2 maj7 | yes |
| 8 | dominant 7th | 0 4 7 10 | 7 | 0 maj | 1 b7 | yes |
| 9 | minor 7th | 0 3 7 10 | m7 | 1 min | 1 b7 | yes |
| 10 | half-diminished | 0 3 6 10 | m7b5 | 2 dim | 1 b7 | yes |
| 11 | diminished 7th | 0 3 6 9 | dim7 | 2 dim | 4 dim7 | yes |
| 12 | 7sus4 | 0 5 7 10 | 7sus4 | 5 sus4 | 1 b7 | yes |
| 13 | 6th | 0 4 7 9 | 6 | 0 maj | 3 six | yes |
| 14 | minor 6th | 0 3 7 9 | m6 | 1 min | 3 six | yes |
| 15 | augmented | 0 4 8 | aug | 3 aug | 0 none | yes (modes 6, 7) |
| 16 | minor-major 7th | 0 3 7 11 | m(maj7) | 1 min | 2 maj7 | yes (modes 6, 7) |
| 17 | augmented 7th | 0 4 8 10 | 7#5 | 3 aug | 1 b7 | later |
| 18 | augmented major 7th | 0 4 8 11 | maj7#5 | 3 aug | 2 maj7 | yes (modes 6, 7) |
| 19 | maj7#11 | 0 4 7 11 + 6 | maj7(#11) | 0 maj | 2 maj7 | later (tension bit #11) |

Every other triad and seventh combination is computed by formula and named by the rule in
6.4 (for example `7sus2`, `maj7sus4`). The v1 picker does not offer them. Canonical rules: a
power triad ignores the seventh field and all tension bits (writers store 0). dim7 on a
non-dim triad is the same as 6. A 6 on a dim triad is the same as dim7. The ninth flag is
tension bit 9. In v1 it is offered on types 1, 2, 5, 7, 8, 9, 10, 12, 13, 14, giving add9,
madd9, sus4add9, maj9, 9, m9, m9b5, 9sus4, 6/9 and m6/9.

Types 15, 16 and 18 are playable and nameable in v1. They are the diatonic chords of
harmonic minor and melodic minor (4.6), and the picker offers them in every mode. With the
ninth flag they are named augadd9, m(maj9) and maj9#5. Richness ladders are in 9.1, and bass
and arp rules in section 10. The encodings are unchanged.

## 3. Storage

### 3.1 Slot bytes (four bytes per slot)

A song has at most 32 slots (`SC_MAX_CHORDS`): one chord a bar over the longest loop, 32 bars.

| Byte | Bits | Field | Values |
|---|---|---|---|
| 0 | 0-2 | degree | 0..6 = scale degree 1..7 of the song mode. 7 reserved |
| 0 | 3-4 | accidental | 0 natural, 1 flat (-1), 2 sharp (+1), 3 reserved |
| 0 | 5 | triad_explicit | 0 = triad comes from the key (field ignored, write 0). 1 = use the triad field |
| 0 | 6 | seventh_auto | 1 = diatonic seventh (field ignored, write 0). 0 = use the seventh field |
| 0 | 7 | spare | write 0 |
| 1 | 0-2 | triad | 0 maj, 1 min, 2 dim, 3 aug, 4 sus2, 5 sus4, 6 power, 7 reserved |
| 1 | 3-5 | seventh | 0 none, 1 b7, 2 maj7, 3 six, 4 dim7, 5-7 reserved |
| 1 | 6-7 | spare | write 0 |
| 2 | 0..7 | tensions | bit0 9 (iv 2), bit1 b9 (1), bit2 #9 (3), bit3 11 (5), bit4 #11 (6), bit5 13 (9), bit6 b13 (8), bit7 omit5 |
| 3 | 0-3 | bass_interval | 0 = root in the bass, 1..11 = bass note this many semitones above the root, 12-15 reserved |
| 3 | 4-7 | spare | write 0 |

The byte0 hex value is `degree | accidental << 3 | triad_explicit << 5 | seventh_auto << 6`.
So flat adds 0x08, sharp 0x10, explicit triad 0x20 and auto seventh 0x40. The byte1 value is
`triad | seventh << 3`, so b7 = 0x08, maj7 = 0x10, six = 0x18 and dim7 = 0x20.

A zeroed slot (00 00 00 00) is the tonic triad of the key, with no seventh, no tensions and
the root in the bass. That is C in C major and Am in A minor.

Reserved or invalid values (degree 7, accidental 3, triad 7, seventh 5-7, bass 12-15) compile
as degree 0, natural, maj, none and 0. The frame's `SC_HF_INVALID` flag is set, and
`sc_slot_valid()` returns false. This also holds for a field that is ignored at the time (a
triad of 7 with triad_explicit 0): the sound is right, but the slot was written wrongly, so it
is flagged. Spare bits are ignored.

Change from the review proposal: the auto-quality bit is inverted (`triad_explicit`) so a
zeroed slot follows the key. With the old meaning it was a major I even in a minor key. The bit
layout is unchanged.

### 3.2 sc_chord and song fields

```c
typedef struct sc_chord {
    uint8_t  h[4];          /* slot bytes 0..3 (3.1) */
    uint8_t  push;          /* sc_push */
    int8_t   top_tone;      /* index into the frame tone list (7.1), -1 = free */
    int8_t   top_octave;
    uint8_t  section;       /* 0 = goes on; 1, 2, 3 = section A, B, C starts here */
    uint16_t length_16ths;
} sc_chord;                 /* 10 bytes */
```

`sc_song` keeps `key_root` (pc) and gains `uint8_t key_mode`: 0 major, 1 minor (natural),
2 dorian, 3 mixolydian, 4 phrygian, 5 lydian, 6 harmonic minor, 7 melodic minor (ascending
form), 8 locrian. Values of 9 or more compile as major (0) and set `SC_HF_INVALID`. A zeroed
slot is still the tonic triad of the key in every mode. In locrian that tonic is diminished
(Bdim in B locrian). There is no special case for it. `sc_seat` gains
`uint8_t richness` (0..4, or 0xFF = follow the first enabled chords seat). With no enabled
chords seat to follow, and for the values 5..254, the level is 0. In this document "the chords
part" means that first enabled chords seat.

`push` holds 0 none, 1 a 16th, 2 an eighth, 3 a quarter. Its timing rules are in 3.4. A
`top_tone` at or beyond the frame's tone count is treated as free.

### 3.3 Rules for the auto bits

- Everything is relative to the key, so changing `key_root` transposes every slot. Changing
  `key_mode` re-resolves every auto triad and auto seventh. Explicit triads keep their degree
  and quality.
- `triad_explicit = 0`: the triad comes from 4.3. `seventh_auto = 1`: the seventh comes from 4.4.
- Placing a bare chord writes degree, accidental 0, triad_explicit 0, seventh_auto 0. Up (the
  diatonic seventh) sets seventh_auto. The 6th step writes seventh 3. The dominant action
  writes triad_explicit 1 with maj (or sus4 if the slot is sus4) and seventh 1 (b7).
- The borrow action (5.2) writes triad_explicit 1 only when the auto triad would differ.

### 3.4 Pushes and sounding windows

A push makes a chord arrive early. The whole harmony moves: chords, bass, arp and lead all
change at the pushed time, and the previous chord ends there. The slot itself, its length and
the loop length do not change.

1. Take the slots in order. A slot **sounds** if its length is not 0 and it starts before the
   loop end (32 bars at most). The last sounding slot is cut at the loop end. A slot that does
   not sound has a window of length 0, and the rules below skip it.
2. Let P be the length of the previous sounding slot in 16ths, before any push and after the cut
   in rule 1. The first slot's previous slot is the last sounding one.
3. The previous chord always keeps at least one 16th of its own slot. The push used is the
   longest of quarter (4), eighth (2) and 16th (1) that is no longer than the stated push and no
   longer than P - 1. If none fits, there is no push. A push that is too long therefore steps
   down to the next note value. It never lands on a position that no push value names.
4. The window starts at the slot start minus the push, modulo the loop length, and ends where
   the next sounding slot's window starts. A push on the first slot wraps: it takes the tail of
   the last chord. The windows always add up to the loop length.
5. If only one slot sounds, its window is the whole loop, starting in its own tail.
6. Decided: in a chop-ready print the first sounding slot ignores its stated push, so the file
   starts on a struck chord. The last chord then keeps its full tail. The other slots keep their
   pushes, and so does the first slot in live playback and in every other print.
7. Decided: a print can have a count-in, which the player switches on or off. The count-in is
   outside the bar-exact region: it comes before the downbeat, and the loop length, the slot
   positions and the chop points are all measured from the downbeat. Switching it changes nothing
   inside the bar-exact region.

Rules 6 and 7 belong to prints (`sc_print` in `sc.h`: `regions` and `count_in`).

| Previous slot | Stated push | Used |
|---|---|---|
| 1 bar (16) | quarter | quarter |
| 1 beat (4) | quarter | eighth |
| dotted eighth (3) | quarter | eighth |
| eighth (2) | quarter or eighth | 16th |
| 16th (1) | any | none |

## 4. Diatonic resolution

### 4.1 Mode scales and the root

`SCALE[mode][degree]`: major 0 2 4 5 7 9 11, minor 0 2 3 5 7 8 10, dorian 0 2 3 5 7 9 10,
mixolydian 0 2 4 5 7 9 10, phrygian 0 1 3 5 7 8 10, lydian 0 2 4 6 7 9 11,
harmonic minor 0 2 3 5 7 8 11, melodic minor 0 2 3 5 7 9 11, locrian 0 1 3 5 6 8 10.

`root_pc = (key_root + SCALE[mode][degree] + acc) mod 12`, where acc is 0, -1 or +1.

### 4.2 Source mode

The source mode S is the mode whose scale has this root on this degree.

- If accidental = 0, S = the song mode M.
- Otherwise, search in this order: PARALLEL(M), then modes 0..5 in index order, skipping M and
  PARALLEL(M). S is the first mode with `SCALE[S][degree] == SCALE[M][degree] + acc (mod 12)`.
  If no mode matches, S = none.
- For M = 6..8 the search continues after modes 0..5 with modes 6..8, skipping M. For
  M = 0..5 the list stays exactly as above, so modes 6..8 are never searched and every
  existing result is unchanged. For example, bV in major stays S = none; it does not become
  locrian.
- PARALLEL(M): major gives minor, minor gives major, dorian gives major, mixolydian gives
  minor, phrygian gives major, lydian gives minor. This is the same mapping the borrow button
  uses in `chord-input.md`. For the new modes: harmonic minor, melodic minor and locrian all
  give (natural) minor.

### 4.3 Triad

Stacking rule for mode X on degree d: `third = (SCALE[X][(d+2)%7] - SCALE[X][d]) mod 12` and
`fifth = (SCALE[X][(d+4)%7] - SCALE[X][d]) mod 12`. Then (4,7) is maj, (3,7) min, (3,6) dim
and (4,8) aug.

Resolved triad T, checked in this order:

1. If triad_explicit, T = the triad field.
2. If the harmonic-V rule applies (4.5), T = maj.
3. If S exists, T = stacking(S, degree).
4. Otherwise T = maj.

### 4.4 Seventh

If seventh_auto is 0, V = the seventh field. If seventh_auto is 1:

1. If the harmonic-V rule applies, V = b7.
2. If S exists, take `s = (SCALE[S][(d+6)%7] - SCALE[S][d]) mod 12` (10 or 11) and legalize it
   by T: maj takes s, min takes b7, dim takes b7, sus4 takes b7, sus2 takes s, aug takes s,
   power takes none.
3. If S is none, V = b7 (power: none).

In modes 0..5 the auto seventh never produces dim7 or m(maj7). Then apply the canonical rules
in section 2.

Amendment for modes 6..8. If triad_explicit = 0 and S exists, V = s, the stacked seventh,
with no legalization. Here s may be 9 (dim7) or 11 on a minor or aug triad. Only explicit
triads are legalized. When an explicit non-dim triad meets s = 9, that s counts as b7. In
modes 0..5 every auto triad's stacked seventh already equals its legalized value, so this
changes nothing there. dim7 and m(maj7) come out of the auto seventh only in harmonic minor
(i m(maj7), vii dim7) and melodic minor (i m(maj7)).

### 4.5 Harmonic-V rule

This is the harmonic-minor behaviour on V. It applies when the mode is minor or dorian, the
degree is 4, the accidental is 0, triad_explicit = 0 and seventh_auto = 1. Then the chord is
maj + b7 (E7 in A minor). The plain triad stays minor (Em). An explicit minor triad with an
auto seventh gives m7 (Em7). It does not apply in phrygian or mixolydian, where it would
destroy the mode's character. A major V there is an explicit triad, and in phrygian it is
reached through the borrow button. The rule stays limited to minor and dorian. In harmonic
minor and melodic minor, V7 is simply diatonic: the plain triad on degree 5 is already
major V, and its stacked seventh is b7.

### 4.6 Diatonic table (auto triad / auto seventh chord; numerals as displayed, 6.8)

| Deg | major | minor | dorian | mixolydian | phrygian | lydian |
|---|---|---|---|---|---|---|
| 1 | I / maj7 | i / m7 | i / m7 | I / 7 | i / m7 | I / maj7 |
| 2 | ii / m7 | ii° / m7b5 | ii / m7 | ii / m7 | bII / maj7 | II / 7 |
| 3 | iii / m7 | bIII / maj7 | bIII / maj7 | iii° / m7b5 | bIII / 7 | iii / m7 |
| 4 | IV / maj7 | iv / m7 | IV / 7 | IV / maj7 | iv / m7 | #iv° / m7b5 |
| 5 | V / 7 | v / **7 (V7)** | v / **7 (V7)** | v / m7 | v° / m7b5 | V / maj7 |
| 6 | vi / m7 | bVI / maj7 | vi° / m7b5 | vi / m7 | bVI / maj7 | vi / m7 |
| 7 | vii° / m7b5 | bVII / 7 | bVII / maj7 | bVII / maj7 | bvii / m7 | vii / m7 |

The bug fix is visible here. Today "7" gives C7 on I and Bdim7 on vii in C major. The model
gives Cmaj7 and Bm7b5 (tests 1 and 7).

Modes 6..8, with the same stacking rule:

| Deg | harmonic minor | melodic minor | locrian |
|---|---|---|---|
| 1 | i / m(maj7) | i / m(maj7) | i° / m7b5 |
| 2 | ii° / m7b5 | ii / m7 | bII / maj7 |
| 3 | bIII+ / maj7#5 | bIII+ / maj7#5 | biii / m7 |
| 4 | iv / m7 | IV / 7 | iv / m7 |
| 5 | V / 7 | V / 7 | bV / maj7 |
| 6 | bVI / maj7 | vi° / m7b5 | bVI / 7 |
| 7 | vii° / dim7 | vii° / m7b5 | bvii / m7 |

### 4.7 What the three newer modes need from the button layout

This section states what the harmony needs. It does not place anything on a button.
**It needs an interaction review**: the layouts in `chord-input.md` section 6 were written by
analogy with the six older modes. "Offer first" means the chords that make a loop in this mode
work, best first. "Offer second" means useful but not needed for a first loop.

| Mode | Home | Offer first | Offer second | Keep out of the way |
|---|---|---|---|---|
| harmonic minor | i | i, V, iv, bVI | bVII, bIII (plain major), bII, ii° | bIII+, vii° (it works as V7 without its root) |
| melodic minor | i | i, IV, V, ii | bVI, bVII, bIII (plain major) | bIII+, vi°, vii° |
| locrian | i° | i°, bII, bV, iv | bvii, bVI, i (plain minor), i5 | biii |

Bytes (b0 b1) of the ones that are not the plain degree: harmonic and melodic minor bVII
`0E 00`, plain major bIII `22 00`, bII `09 00`; melodic minor bVI `0D 00`; locrian i `20 01`,
i5 `20 06`.

Points for the review:

1. **Harmonic minor reaches bVII and plain bIII by borrowing.** Both belong to very common minor
   loops (i-bVII-bVI-V and i-bVI-bIII-bVII), but the third degree gives the augmented bIII+ and
   the seventh gives vii°. Decided: this mode borrows from natural minor, which gives v, bIII and
   bVII (5.2). The cost is that I, ii, iii, IV and vi need the detail view.
2. **The auto seventh on i is m(maj7)** in harmonic and melodic minor. That is right for the
   mode, but it is a tense colour, not a resting one. The resting colours are the plain triad,
   m6 (`00 18`) and m7 (`00 08`). m6 is one more Up step. m7 is not on any Up step in these two
   modes, so it needs a route.
3. **Locrian's home chord is unstable.** That is the mode's character, so i° stays the home.
   bII and bV are its colour. The layout has bV in the first bank, but bII only in the second.

## 5. Borrowed and other non-diatonic chords

### 5.1 Worked examples (C major unless noted; bytes b0 b1 b2 b3)

| Chord | Numeral | Bytes | How it resolves |
|---|---|---|---|
| Fm | iv | 23 01 00 00 | degree 3, explicit min |
| Fm6 | iv6 | 23 19 00 00 | explicit min, seventh six |
| Gm | v | 24 01 00 00 | explicit min |
| Ab | bVI | 0D 00 00 00 | degree 5 flat, S = minor, auto maj |
| Abmaj7 | bVImaj7 | 4D 00 00 00 | auto seventh from minor |
| Bb | bVII | 0E 00 00 00 | S = minor |
| Bb7 | bVII7 | 4E 00 00 00 | minor's degree 7 seventh is b7 |
| Eb | bIII | 0A 00 00 00 | S = minor |
| Db | bII | 09 00 00 00 | S = phrygian, auto maj |
| F#m7b5 | #ivø7 | 53 00 00 00 | degree 3 sharp, S = lydian, auto dim + b7 (a lydian chord, so rule 3 in 6.8) |
| C#dim7 | vii°7/ii | 30 22 00 00 | degree 0 sharp, explicit dim, dim7 |
| D7 | V7/V | 21 08 00 00 | explicit maj + b7 |
| E7 | V7/vi | 22 08 00 00 | explicit maj + b7 |
| C7 | V7/IV | 00 08 00 00 | auto triad, explicit b7 |
| Db7 | subV7 | 09 08 00 00 | tritone substitute of G7 |
| A minor: E | V | 24 00 00 00 | explicit maj |
| A minor: A | I | 20 00 00 00 | explicit maj (raised third) |
| A minor: Bb | bII | 09 00 00 00 | S = phrygian |

The canonical spelling of a root (what the UI writes for a newly chosen one) works like this. A root
in the key is its plain degree. Otherwise there are at most two candidates: (d, flat) where
`SCALE[M][d] = rel + 1` and (d, sharp) where `SCALE[M][d] = rel - 1`. The first rule that fits:

1. The flat, if 4.2 finds a source mode for it and that mode's triad there is the chord's triad.
2. The sharp, on the same two conditions. So a borrowed chord is written as the borrow action (5.2)
   writes it.
3. For sus2, sus4 and power: the flat if it has a source mode, else the sharp if it has one. There
   is no third to disagree with that mode's.
4. The one whose spelled triad has fewer accidentals. Root, third and fifth each stand on their own
   letter (6.2, before any respelling), and a double accidental counts 2. A tie goes to the flat. A
   sus or power chord counts as a major triad here.

Examples in C major: Db, Eb, Gb, Ab and Bb; C#m, Ebm, F#m, G#m and Bbm; every diminished chord on
the sharp. F#m is F# A C#, two accidentals; Gbm would be Gb Bbb Db, four. In A minor C#m and F#m come
from rule 2. In C minor rule 4 gives #III (E), not bIV.

The rule is for new choices only (`sc_slot_set_root`). A stored slot keeps its bytes, and its name and
its sound come from those bytes alone.

The tritone-substitute action moves the root by 6 semitones, respells it by the rule above,
and stores explicit maj (or sus4) + b7. The dominant action keeps the root.

### 5.2 The borrow action per mode

Result bytes (byte0 byte1) for each degree. "same" means the chord does not change: the
alternate is dimmed and does nothing. Applying borrow to a slot that already equals the result
restores the diatonic chord (accidental 0, triad_explicit 0). Seventh bits and tensions are
kept, and an auto seventh then resolves in the source mode.

| Mode (from) | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| major (minor) | i 20 01 | ii° 21 02 | bIII 0A 00 | iv 23 01 | v 24 01 | bVI 0D 00 | bVII 0E 00 |
| minor (major) | I 20 00 | ii 21 01 | iii 12 00 | IV 23 00 | V 24 00 | vi 15 00 | vii° 16 00 |
| dorian (major) | I 20 00 | same | iii 12 00 | same | V 24 00 | vi 25 01 | vii° 16 00 |
| mixolydian (minor) | i 20 01 | ii° 21 02 | bIII 0A 00 | iv 23 01 | same | bVI 0D 00 | same |
| phrygian (major) | I 20 00 | ii 11 00 | iii 12 00 | IV 23 00 | V 24 00 | vi 15 00 | vii° 16 00 |
| lydian (minor) | i 20 01 | ii° 21 02 | bIII 0A 00 | iv 0B 00 | v 24 01 | bVI 0D 00 | bVII 0E 00 |
| harmonic minor (minor) | same | same | bIII 22 00 | same | v 24 01 | same | bVII 0E 00 |
| melodic minor (minor) | same | ii° 21 02 | bIII 22 00 | iv 23 01 | v 24 01 | bVI 0D 00 | bVII 0E 00 |
| locrian (minor) | i 20 01 | ii° 11 00 | bIII 22 00 | same | v 14 00 | same | bVII 26 00 |

The algorithm: `r' = SCALE[P][d]` and `acc = r' - SCALE[M][d]`, which is always -1, 0 or +1
for these pairs. If acc is not 0, store degree and accidental with an auto triad; 4.2 then
finds S = P. If acc is 0, store an explicit `stacking(P, d)` unless it equals the auto triad.

## 6. Display naming

### 6.1 Tonic spelling

The tonic is spelled so that the key signature of its relative major has the fewest
accidentals. On a tie (6 against 6) the sharp spelling wins, because then the single awkward
note (E#) falls on the diminished degree.

| pc | major | minor | dorian | mixolydian | phrygian | lydian |
|---|---|---|---|---|---|---|
| 0 | C | C | C | C | C | C |
| 1 | Db | C# | C# | C# | C# | Db |
| 2 | D | D | D | D | D | D |
| 3 | Eb | D# | Eb | Eb | D# | Eb |
| 4 | E | E | E | E | E | E |
| 5 | F | F | F | F | F | F |
| 6 | F# | F# | F# | F# | F# | Gb |
| 7 | G | G | G | G | G | G |
| 8 | Ab | G# | G# | Ab | G# | Ab |
| 9 | A | A | A | A | A | A |
| 10 | Bb | Bb | Bb | Bb | A# | Bb |
| 11 | B | B | B | B | B | B |

A key is a sharp key if that signature has sharps, and a flat key if it has flats. A key with
no accidentals counts as flat.

Modes 6..8. Harmonic minor and melodic minor use the natural minor's signature, so their
tonic spellings and their sharp or flat side are those of the minor column. Locrian's
relative major is pc + 1. One extra tie rule: if the sharp spelling would make the tonic
itself E# or B#, use flats. That case is pc 5, which is F locrian.

| pc | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| harmonic / melodic minor | C | C# | D | D# | E | F | F# | G | G# | A | Bb | B |
| locrian | C | C# | D | D# | E | F | F# | G | G# | A | A# | B |

### 6.2 Root and note spelling

Letters are C D E F G A B with natural pcs 0 2 4 5 7 9 11. The root letter is
`(tonic_letter + degree) mod 7`. Its accidental is `a = ((root_pc - natural_pc + 18) mod 12) - 6`.

Respell when |a| > 1, when the name is Cb or Fb in a sharp key, or when it is E# or B# in a
flat key. A respelled name comes from the key's list: flats C Db D Eb E F Gb G Ab A Bb B,
sharps C C# D D# E F F# G G# A A# B. Text is ASCII: `b` for flat, `#` for sharp.

### 6.3 Bass note

The bass letter is `root_letter + STEP[iv]` with STEP = {0,1,1,2,2,3,3,4,5,5,6,6}. Three
exceptions, so that a chord's own tone in the bass is spelled as that tone: iv 6 on a dim triad
uses 4 (its b5), iv 8 on an aug triad uses 4 (its #5), and iv 9 on a dim7 chord uses 6 (its
seventh). The accidental and respelling follow 6.2. Example: in E harmonic minor,
`46 00 00 09` is `D#dim7/C`, not `D#dim7/B#`.

### 6.4 Suffix

| triad \ seventh | none | b7 | maj7 | six | dim7 |
|---|---|---|---|---|---|
| maj | (empty) | 7 | maj7 | 6 | = six |
| min | m | m7 | m(maj7) | m6 | = six |
| dim | dim | m7b5 | dim(maj7) | = dim7 | dim7 |
| aug | aug | 7#5 | maj7#5 | aug6 | = six |
| sus2 | sus2 | 7sus2 | maj7sus2 | 6sus2 | = six |
| sus4 | sus4 | 7sus4 | maj7sus4 | 6sus4 | = six |
| power | 5 | 5 | 5 | 5 | 5 |

### 6.5 Tensions

Tension bits whose interval equals a chord tone are skipped. Examples: 9 on sus2, #11 with a
b5, b13 with a #5.

1. Natural tensions (9, 11, 13). With b7 or maj7, replace the first `7` in the suffix by the
   highest set natural (`maj7` becomes `maj9`, `m7b5` becomes `m9b5`, `7sus4` becomes
   `13sus4`). Lower naturals are implied. With six, 9 turns `6` into `6/9`, and 11 appends
   `add11`: `C6add11`, `C6/9add11`, `Am6add11`. A sixth chord is not a stack of thirds, so an
   11 on it is never implied and always written. 13 is the sixth itself, so it is skipped. With
   no seventh, append `add9`, `add11`, `add13` in ascending order (minor: `madd9`). With dim7,
   append `add9` and `add11` the same way.
2. Other bits (b9, #9, #11, b13), in bit order, comma-separated inside one pair of brackets:
   `7(b9)`, `maj7(#11)`.
3. omit5 appends `(no5)`.
4. A non-zero bass appends `/` and the bass note.

Order: root, suffix, bracket group, `(no5)`, slash.

### 6.6 Length

The full symbol is at most 15 characters (buffer `SC_SYMBOL_MAX` = 16 with the NUL). The grid
form is at most 9. When a form is too long, apply these steps in order until it fits:

1. Drop `(no5)`.
2. Replace the bracket group with `*`, meaning "more in the detail view": `Cmaj7(#11)` becomes
   `Cmaj7*` in the grid. (Not `+`: on a chord symbol that reads as a raised fifth, so `Cmaj7+`
   would name a different chord.)
3. Replace `sus4` with `sus`.
4. Move the slash bass to the cell's second line. Skipped when there is no second line.
5. Truncate to limit - 1 characters and add `~`.

The longest v1 symbol before shortening is 18 characters: sus4 with the ninth, omit5 and a
slash bass, for example `G#sus4add9(no5)/D#`. In the full form step 1 turns it into
`G#sus4add9/D#` (13), and the grid form is `G#susadd9` with `/D#` on the second line. After
sus4add9 come `C#m(maj9)(no5)/G#` and `C#augadd9(no5)/G#` (17) and `C#maj9#5(no5)/G#` (16),
which also lose `(no5)`. The longest symbols shown whole have exactly 15 characters:
`C#9sus4(no5)/G#`, `C#7sus4(no5)/G#` and `G#madd9(no5)/D#`.

A stated v1 symbol must never reach step 5, and the tests check this. A "sounds as" line, or a
chord built in the detail view, may reach it.

### 6.6.1 The "sounds as" line

The "sounds as" line names the stated chord plus `add_mask[r]`. Each added interval first
becomes a slot field, then 6.4 to 6.6 run as usual. Take the rows in this order:

| Added interval | Becomes |
|---|---|
| 11 | seventh = maj7 |
| 10 | seventh = b7 |
| 9 | seventh = six if the chord has no seventh or sixth yet, otherwise tension 13 |
| 2, 1, 3, 5, 6, 8 | tension 9, b9, #9, 11, #11, b13 |

The seventh comes first because it decides what an added 9 is: C plus 9 alone is `C6`, but C
plus 11 and 9 is `Cmaj13`. A stated seventh or sixth is never replaced. On a dim triad an added
9 gives dim7. Dropped notes (a rootless voicing, or the fifth under V3) do not change the name.
If nothing is added, the result is the stated symbol and the UI hides the line.

| Stated | Added intervals | Sounds as |
|---|---|---|
| C | 2 11 | Cmaj9 |
| C, root pinned on top | 2 9 | C6/9 |
| Em | 5 | Emadd11 |
| Em | 5 10 | Em11 |
| Dsus2 | 9 | D6sus2 |
| Gsus4 | 2 9 10 | G13sus4 |
| E7 going to Am | 1 8 | E7(b9,b13) |
| Db7 going to C | 2 6 9 | Db13(#11) |

As in 6.5, the highest natural implies the lower ones, so `Em11` here does not claim that the 9
sounds. In C major it does not, because F# is outside the key.

### 6.7 Examples

`Cmaj7`, `Bm7b5`, `G#dim7`, `E5`, `Fadd9`, `Amadd9`, `C6/9`, `G13`, `E7(b9)`, `C(no5)`, `Am7/G`.

### 6.8 Roman numerals

Numerals use major-scale-relative accidentals, the convention in `chord-input.md`:
`rel = (root_pc - key_root) mod 12` and `acc = rel - SCALE[major][degree]`, wrapped to
-6..5. If |acc| > 1, use the neighbouring degree that gives |acc| <= 1. The prefix is `b` or
`#`, then I..VII. The numeral is upper case for a major third or no third, and lower case for
a minor third. The suffix is the 6.4/6.5 suffix with these changes: a leading `m` is removed
on minor chords, `dim` becomes `°`, `dim7` becomes `°7`, `m7b5` becomes `ø7`, `m9b5` becomes
`ø9` and `aug` becomes `+`. These two glyphs are UTF-8 and the bitmap font must include them.
On aug triads, `aug` and `#5` are removed from the suffix and `+` follows the numeral
directly: `bIII+`, `bIII+maj7`, `V+7`. A minor-major 7th shows as `i(maj7)`.

Precedence, first match wins:

1. **Diatonic**: accidental 0 and T equals the mode's stacked triad. V is none or the
   diatonic seventh (auto-resolved slots, including harmonic V, count as diatonic). Gives the
   plain numeral.
2. **Secondary dominant**: family DOM, or a major triad with no seventh whose next slot's root
   is the target. The root is a perfect fifth above the root of a diatonic maj or min triad on
   degree t, with t != 0. Gives `V`, `V7` or `V9` + `/` + the target's numeral.
3. **Borrowed**: the chord equals the stacked triad (and seventh, if any) of any of modes 0..5
   on that root, whatever the song mode. Gives the plain numeral.
4. **Tritone substitute**: DOM whose root is one semitone above a diatonic maj or min root.
   Gives `subV7`, plus `/x` when the target is not the tonic.
5. **Secondary leading tone**: dim7 or m7b5 (or a dim triad whose next slot's root is the
   target), one semitone below a diatonic maj or min root other than the tonic. Gives
   `vii°7/x`, `viiø7/x` or `vii°/x`.
6. **Plain**: the numeral with its accidental and real quality.

A slash bass appends `/` plus a figure. Arabic figures cannot be confused with roman targets.
A plain 3, 5, 6 or 7 means the chord's **own** third, fifth, sixth or seventh, whatever its
size. "Own" comes from the resolved triad and seventh. omit5 does not matter here: a fifth in
the bass is still the fifth. Any other bass note takes its figure from this table. Where the
plain figure would already mean the chord's own tone, an accidental says how the bass differs
from that tone.

| Interval | Figure | Interval | Figure |
|---|---|---|---|
| 1 | b2 | 7 | 5; `#5` if the own fifth is 6 (dim); `b5` if it is 8 (aug) |
| 2 | 2 | 8 | b6 |
| 3 | b3 | 9 | 6 |
| 4 | 3; `#3` if the own third is 3 (min, dim) | 10 | b7 |
| 5 | 4 | 11 | 7; `#7` if the own seventh is b7 or dim7 |
| 6 | #4 | | |

So no two bass notes under the same chord share a figure. Examples:

| Key | Bytes | Symbol | Numeral |
|---|---|---|---|
| A minor | 00 00 00 03 | Am/C | i/3 |
| A minor | 00 00 00 04 | Am/C# | i/#3 |
| A minor | 00 00 00 0B | Am/G# | i/7 |
| A minor | 40 00 00 0A | Am7/G | i7/7 |
| A minor | 40 00 00 0B | Am7/G# | i7/#7 |
| C major | 06 00 00 06 | Bdim/F | vii°/5 |
| C major | 06 00 00 07 | Bdim/F# | vii°/#5 |
| A harmonic minor | 02 00 00 07 | Caug/G | bIII+/b5 |
| C major | 24 05 00 04 | Gsus4/B | Vsus4/3 |

The figure is only a name. Whether the bass counts as a chord tone for the players is decided in
7.2 step 6.

## 7. The harmony frame

### 7.1 Struct

```c
typedef struct sc_harmony_frame {   /* offset */
    uint8_t  root_pc;        /*  0 */
    uint8_t  bass_pc;        /*  1  root_pc unless bass_interval is set */
    uint8_t  bass_iv;        /*  2  0..11 */
    uint8_t  family;         /*  3  sc_family */
    uint8_t  tone_count;     /*  4  1..6 */
    uint8_t  flags;          /*  5  SC_HF_* */
    uint8_t  resolve;        /*  6  sc_resolve */
    uint8_t  avoid_steps;    /*  7  bit k: scale step k is an avoid note */
    uint8_t  tone_iv[6];     /*  8  stated tones, frame order */
    uint8_t  tone_role[6];   /* 14  sc_role per tone */
    uint8_t  scale_iv[7];    /* 20  chord scale by step, scale_iv[0] = 0 */
    uint8_t  stated_rung;    /* 27  k, 0..4 (9.2) */
    uint16_t stated_mask;    /* 28  bit i: interval i is a stated tone */
    uint16_t avail_mask;     /* 30  tensions the engine may add */
    uint16_t add_mask[5];    /* 32  per richness 0..4: intervals the engine adds */
    uint16_t lead_mask;      /* 42  (scale minus avoid) | stated */
} sc_harmony_frame;          /* 44 bytes, alignment 2; _Static_assert the size */
```

The enums are as follows.

- `sc_family`: 0 MAJ (maj with none, maj7 or six), 1 MIN (min with none, b7 or six), 2 DOM
  (maj + b7), 3 HDIM (dim with none or b7), 4 DIM7, 5 SUS4, 6 SUS2, 7 POWER, 8 AUG, 9 MINMAJ.
  Unlisted later combinations take the family of their triad.
- `sc_role`: 0 ROOT, 1 THIRD, 2 SUS, 3 FIFTH (perfect), 4 ALT_FIFTH, 5 SEVENTH (b7, maj7,
  dim7), 6 SIXTH, 7 TENSION.
- `sc_resolve`: 0 NONE, 1 FIFTH_TO_MAJOR, 2 FIFTH_TO_MINOR, 3 SEMITONE_DOWN, 4 OTHER.
- Flags: bit0 OMIT5, bit1 NO_THIRD (sus and power), bit2 FIFTH_ALTERED, bit3 BASS_NONCHORD,
  bit4 NO_ADD (POWER, DIM7; AUG and MINMAJ now have ladders, 9.1), bit5 HARMONIC_V, bit6 BORROWED (accidental != 0 or
  T differs from the diatonic triad; the harmonic V of 4.5 counts as diatonic and is not
  marked), bit7 INVALID. FIFTH_ALTERED and NO_THIRD come from the triad, also with omit5.

The frame order of tones is: root, then the third or sus tone, then the fifth (left out with
omit5), then the seventh or sixth, then stated tensions in bit order. Tensions are skipped
when their pc is already present. At most 6 tones are kept: if there are more, drop the
perfect fifth first, then the last tensions. `top_tone` indexes this list, as it does today.

### 7.2 Fill algorithm (main thread, all slots, bounded, no allocation)

Pass 1, for each slot:

1. Decode and validate (3.1).
2. Compute root_pc (4.1).
3. Find the source mode S (4.2).
4. Resolve T (4.3) and V (4.4).
5. Apply the canonical rules (section 2).
6. Build the tone list, roles, stated_mask and family.

Pass 2, for each slot, with the next slot `(i + 1) mod chord_count`:

1. Set resolve for DOM (8.2). Use NONE for every other family.
2. Choose the chord scale (8.1, 8.2).
3. Compute the avoid steps (8.3).
4. Compute avail_mask (8.4).
5. Compute stated_rung and add_mask[0..4] (9).
6. Set bass_pc = (root + bass_iv) mod 12. Set BASS_NONCHORD unless bass_iv is a stated tone
   (stated tensions count) or the triad's own fifth. The fifth counts even when omit5 or the
   6-tone limit took it off the tone list: `C(no5)/G` and an 11th chord over its fifth are
   inversions, not pedal notes. Under dim and aug triads interval 7 is not the triad's fifth,
   so `Bdim/F#` and `Caug/G` are BASS_NONCHORD.
7. Set the remaining flags and lead_mask.

In a loop of one slot, the next slot is the slot itself. Editing slot i can change only frames
i and i-1. Compiling the whole song gives the same result and is what the engine does. The
audio thread only reads frames.

## 8. Tension availability

### 8.1 Chord scales

Templates (intervals by step 0..6): ION 0 2 4 5 7 9 11, DOR 0 2 3 5 7 9 10, PHR 0 1 3 5 7 8 10,
LYD 0 2 4 6 7 9 11, MIX 0 2 4 5 7 9 10, AEO 0 2 3 5 7 8 10, LOC 0 1 3 5 6 8 10,
PHD 0 1 4 5 7 8 10, LDOM 0 2 4 6 7 9 10, LOC2 0 2 3 5 6 8 10, MELM 0 2 3 5 7 9 11,
DIMH 0 1 3 4 6 8 9, LYDAUG 0 2 4 6 8 9 11.

Candidates, in tie order:

| Chord | Candidates |
|---|---|
| maj triad, maj6 | ION, LYD, MIX, PHD |
| maj7 | ION, LYD |
| min triad, m7 | DOR, AEO, PHR |
| m6 | DOR, MELM |
| DOM | 8.2 |
| HDIM | LOC, LOC2 |
| DIM7 | DIMH |
| SUS4 (incl. 7sus4) | MIX, ION, DOR, AEO, PHR |
| SUS2 | ION, MIX, DOR, AEO, LYD |
| POWER | ION, MIX, DOR, AEO, PHR |
| AUG / MINMAJ | LYDAUG / MELM |

Steps:

1. Keep only the candidates that contain every non-tension chord-tone interval. If none
   remain, use the first candidate on the list.
2. Pick the one with the largest overlap. Overlap is the number of the scale's 7 pcs
   (root + interval) that lie in the key-mode scale. Ties go to list order.
3. Each stated tone, and a bass interval that is not a stated tone, that is missing from the
   scale replaces the note at its step. Go in this order: non-tension chord tones (they can only
   be missing after the fallback in step 1), then tensions in bit order, then the bass. The step
   map is 1,2 to step 1; 3 to step 1 if the triad has a major third, else step 2; 4 to step 2;
   5 to step 3; 6 to step 4 on a dim triad, else step 3; 7 to step 4; 8 to step 4 on an aug
   triad, else step 5; 9 to step 6 for dim7, else step 5; 10,11 to step 6. The replacement is
   skipped when the step holds a stated tone, tensions included. So with both b9 and #9, the b9
   takes step 1; the #9 still sounds, and lead_mask includes it.

   Examples in A harmonic minor. `41 00 40 00`, Bm7b5(b13): G replaces the G# of LOC6 at step 5.
   `42 00 10 00`, Cmaj7#5(#11): F# replaces F at step 3. `02 00 80 07`, Caug(no5)/G: G
   replaces G# at step 4. For `02 00 00 07`, Caug/G, step 4 holds the chord's own G#, so the
   scale stays as it is, and only the bass plays G. Fallback, in C major: `64 03 00 00`, G7#5, is
   on no scale of its list, so LYDAUG gets F at step 6 in place of F#.

Every diatonic chord gets its mode rotation, because the rotation's overlap is 7.

Modes 6 and 7 add more templates: HMIN 0 2 3 5 7 8 11, LOC6 0 1 3 5 6 9 10,
ION5 0 2 4 5 8 9 11, DOR4 0 2 3 6 7 9 10, LYD2 0 3 4 6 7 9 11, DORB2 0 1 3 5 7 9 10,
MIXB6 0 2 4 5 7 8 10, ALT 0 1 3 4 6 8 10. When key_mode is 6 or 7, every family's list,
including the 8.2 step 3 list, is extended at its end by the extension set {HMIN, MELM, LOC6,
ION5, DOR4, LYD2, DORB2, MIXB6, ALT, PHD, LDOM, LOC2, LYDAUG, DIMH}. Templates already on the
list keep their place. The filter in step 1 then applies as usual. MINMAJ's list is MELM, plus
HMIN when key_mode is 6 or 7. For key_mode 0..5 and 8 the lists are unchanged; locrian's
rotations are the ordinary seven modes.

### 8.2 Dominants

Let n be the next slot's root and third. The rules are checked in order:

1. If `n.root == root + 5`, the chord resolves down a fifth: use PHD when the next chord has a
   minor third, otherwise MIX (resolve 2 or 1).
2. If `n.root == root - 1`, use LDOM (resolve 3).
3. Otherwise pick the largest overlap among MIX, LDOM, PHD in that tie order (resolve 4).

So V7 to I gets 9 and 13, and V7 to a minor chord gets b9 and b13. A tritone substitute or a
bVII7 going to I in major gets 9, #11 and 13. A diatonic bVII7 in minor stays MIX.

### 8.3 Avoid notes

A scale note at step k >= 1 is avoid if it is not a stated tone and is one semitone above a
non-tension chord tone. Exceptions: on DOM, intervals 1 and 8 are never avoid. On SUS4 and
SUS2, intervals 3 and 4 are always avoid.

### 8.4 Availability and the never-rules

An interval n is available when every one of these holds:

1. n is in {1, 2, 3, 5, 6, 8, 9}, in the chord scale, not avoid, and not a stated tone.
2. N1: n = 5 is not allowed when the chord has interval 4 (no natural 11 with a major third).
3. N2: n = 1 and n = 3 only on DOM (no b9 or #9 except on a dominant).
4. N3: if top_tone >= 0, then `(top_pc - (root + n)) mod 12 != 1` (nothing a semitone or a
   minor ninth below the pinned top). The same test also applies to the "7" item in 9.3.
5. N4: if a stated tension already fills n's class, n is blocked. The classes are
   {1, 2, 3}, {5, 6} and {8, 9}.
6. N5: the NO_ADD families get an empty mask.

Never-rules for the voicer, which all parts check on MIDI notes:

- V1: no seconds (adjacent notes 1 or 2 apart) with the lower note below 60.
- V2: no thirds (3 or 4 apart) with the lower note below 48.
- V3: when b13 (interval 8) sounds as an engine addition, drop the perfect fifth.
- V4: sus chords never sound interval 3 or 4 in any part, unless the user stated it as the bass
  (`Gsus4/B`). Then only the bass plays it.
- V5: the N3 test applies to the voicer's actual top note when top_tone = -1.

### 8.5 Tables

The available tensions of each scale depend on the chord family on that root.

| Scale of the degree | diatonic triad or 7th | sus4 on that degree | sus2 on that degree |
|---|---|---|---|
| ION | 9, 13 | 9, 13 | 11, 13 |
| DOR | 9, 11, 13 | 9, 13 | 11, 13 |
| PHR | 11 | none (PHR) | 11 (AEO) |
| LYD | 9, #11, 13 | 9, 13 (ION) | #11, 13 |
| MIX | 9, 13 | 9, 13 | 11, 13 |
| AEO | 9, 11 | 9 | 11 |
| LOC | 11, b13 | none (PHR) | 11 (AEO) |
| PHD (DOM, resolve 2) | b9, b13 | | |
| LDOM (DOM, resolve 3) | 9, #11, 13 | | |
| HMIN (m(maj7)) | 9, 11 | | |
| MELM (m(maj7)) | 9, 11, 13 | | |
| LOC6 (m7b5) | 11, 13 | | |
| ION5 (maj7#5) | 9 | | |
| LYDAUG (maj7#5) | 9, #11 | | |
| DOR4 (m7) | 9, #11, 13 | | |
| LYD2 (maj7) | #11, 13 | | |
| DORB2 (m7) | 11, 13 | | |
| MIXB6 (7) | 9, b13 | | |
| LOC2 (m7b5) | 9, 11, b13 | | |
| ALT (m7b5) | b13 | | |
| DIMH (dim7) | none (NO_ADD) | | |

For the new-mode scales, sus4 and sus2 follow 8.1 and 8.3 directly. They are not tabulated.

Per mode, the degree's scale (rows are degrees, columns are modes):

| Deg | major | minor | dorian | mixolydian | phrygian | lydian |
|---|---|---|---|---|---|---|
| 1 | ION | AEO | DOR | MIX* | PHR | LYD |
| 2 | DOR | LOC | PHR | AEO | LYD | MIX* |
| 3 | PHR | ION | LYD | LOC | MIX* | AEO |
| 4 | LYD | DOR | MIX* | ION | AEO | LOC |
| 5 | MIX* | PHR (V7: 8.2) | AEO (V7: 8.2) | DOR | LOC | ION |
| 6 | AEO | LYD | LOC | PHR | ION | DOR |
| 7 | LOC | MIX* | ION | LYD | DOR | PHR |

\* When the seventh is present the chord is DOM, and 8.2 applies. It stays MIX when the
chord resolves down a fifth to a major chord, or when MIX has the best overlap. Example: the
minor key's V7 going to i uses PHD (b9, b13).

Modes 6..8, with the same layout:

| Deg | harmonic minor | melodic minor | locrian |
|---|---|---|---|
| 1 | HMIN | MELM | LOC |
| 2 | LOC6 | DORB2 | ION |
| 3 | ION5 | LYDAUG | DOR |
| 4 | DOR4 | LDOM* | PHR |
| 5 | PHD* | MIXB6* | LYD |
| 6 | LYD2 | LOC2 | MIX* |
| 7 | DIMH | ALT | AEO |

\* As above: these are DOM chords, and 8.2 picks their scale. In these keys the step 3
overlap returns the rotation, and harmonic minor's V7 going to i resolves to PHD by step 1.

## 9. Richness

### 9.1 Ladders

Each rung is an absolute set of wanted items, not cumulative.

| Family | r0 | r1 | r2 | r3 | r4 |
|---|---|---|---|---|---|
| MAJ | - | 9' | 7 | 7, 9 | 7, 9, X |
| MIN | - | 9* | 7 | 7, 9* | 7, 9*, 11 |
| DOM | - | - | - | 9c | 9c, 13c, #11 |
| HDIM | - | - | 7 | 7, 11 | 7, 11, b13 |
| SUS4 | - | 9 | 7 | 7, 9 | 7, 9, 13 |
| SUS2 | - | - | 13 | 13 | 13, 11 (voiced as a fourths stack) |
| AUG | - | 9 | 7 | 7, 9 | 7, 9, #11 |
| MINMAJ | - | 9* | 7 | 7, 9* | 7, 9*, 11 |
| DIM7, POWER | - | - | - | - | - |

AUG and MINMAJ rows are new (they were NO_ADD). For AUG the "7" item is maj7 (11) when it is
in the scale and passes N3, and never b7. MINMAJ always has its seventh stated, so its "7"
item adds nothing.

### 9.2 Stated rung and combination with stated tones

Only stated tones with the TENSION role count here, so a bit that repeats a chord tone (13 on a
sixth chord) does not. `k = 4` if V != none and an 11-class or 13-class tension is stated.
Otherwise `k = (V != none ? 2 : 0) + (any tension stated ? 1 : 0)`. The effective rung is
`e = max(k, r)`. `add_mask[0]` is always 0. For r = 1..4,
`add_mask[r] = resolve(ladder[family][e]) & ~stated_mask`.

So level 0 plays exactly what was stated, and any chord can be had without additions. From
level 1 up, a stated chord starts at its own rung, and a whole progression at one richness has
a uniform density. Example: at r = 2 the triads gain sevenths and stated sevenths stay as
sevenths. A stated ninth flag is always heard, at every richness. Fadd9 at r2 sounds as
Fmaj9. An add chord (V = none) counts as a triad with one added note, so Cadd11 does not turn
into a seventh chord below r2.

### 9.3 Item resolution

"Available" means in avail_mask (8.4).

- **7** adds nothing if V != none. Otherwise, by family:
  - MAJ: maj7 (11) if it is in the scale and passes N3, else 13 if available.
  - MIN: b7 if it is in the scale and passes N3, else 13. Amendment: between those two, try
    maj7 (11) if it is in the scale and passes N3. Only the HMIN and MELM scales lack b7, and
    they appear only in modes 6 and 7, so modes 0..5 are unchanged.
  - HDIM and SUS4: b7 if it is in the scale and passes N3.
  - Richness never adds b7 to a major triad, and never adds dim7.
- **9'** is 9, but 13 when the pinned top is the root.
- **9\*** is 9, else 11. This is how iii and other phrygian chords skip the 9.
- **9c** is 9, else b9.
- **13c** is 13, else b13.
- **X** is #11, else 13.
- **11, #11, 13, b13** each add their interval only if it is available.
- **Already stated.** 9', 9\* and 9c add nothing when a 9-class tension (1, 2 or 3) is stated.
  X adds nothing when an 11-class tension (5 or 6) is stated. The "else" choices are for a note
  that does not fit, not for one that is already there. Without this rule Am9 would gain an 11.

The degree acts through the chord scale. iii and vii get no 9. IV, bVI and the other lydian
chords get #11 at r4. V and the other MIX major triads have no maj7, so they get 6 instead.
The next chord acts through the scale choice for DOM in 8.2. The pinned top acts through N3
and 9'.

### 9.4 Per part

Each part with notes reads `add_mask[richness]`. A part with richness 0xFF uses the chords
part's level. New seats are created with 0, and migrated songs use 0 everywhere.

Decided: the default comes from the style. Applying a style sets the richness of every seat,
except that a seat set to 0xFF keeps following the chords part. A level set afterwards wins.

| Level | Styles |
|---|---|
| 0 | rock, metal, djent, punk, surf (power chords and open fifths); classical, bluegrass, norteno, ragtime, folk, tango (plain triads: an added ninth takes the root's place, 9.5, and the idiom's colours are stated sevenths and suspensions) |
| 1 | every other style |
| 2 | jazz, manouche jazz, western swing, latin / bossa, funk / R&B, soul, gospel, city pop |

Blues and New Orleans are at 1, not 2: level 2 would put a major seventh on their plain I and
IV. On a stated seventh chord levels 0, 1 and 2 sound the same, because its rung is already 2
(9.2). Additions to it start at level 3.

### 9.5 Note budget (chords part)

The chords part plays 3 to 5 notes, and at most `SC_MAX_CHORD_NOTES` (6) when only stated
tones are present. To fit, drop in this order:

1. The root, when the bass part is active, bass_iv is 0 and at least 3 notes remain. With a
   slash bass the bass part is not playing the root, so the chords must keep it. POWER always
   keeps its root.
2. The perfect fifth.
3. Engine items, last listed first: X, 13c, #11, b13, 11, then the 9 items, then 7.

## 10. What the parts may read

The chords part sounds roughly G3 to C5 (55..72), never below E3 (52, about 165 Hz). It is
rootless when the bass part is active (9.5), and V1, V2 and V5 apply. These registers stay
clear after the print is pitched down a whole tone.

Bass (range E1..G2, 28..43). Strong positions are a slot's first tick and beats 1 and 3.

- B1: on strong positions, play the root, the perfect fifth or the octave.
- B2: on weak positions, play the THIRD, SEVENTH or SIXTH roles, or a chromatic approach (one
  semitone from the next slot's first bass note) on the last weak eighth before the change.
  These approach notes are its only notes outside the chord scale.
- B3: never a TENSION or add_mask note on a strong position. The exception is a SUS tone at
  interval 5, which may sound there.
- B4: with FIFTH_ALTERED, never play interval 7. Play the ALT_FIFTH only on weak positions.
- B5: POWER uses only the root, interval 7 and octaves. NO_THIRD forbids 3 and 4.
- B6: with bass_iv != 0, the first tick plays bass_pc. If BASS_NONCHORD is set, the bass
  stays on bass_pc for the whole slot. Otherwise it may move to the other B1/B2 notes after
  the first tick. A stated bass note is played even where B3, B4, B5 or B7 would forbid it.
- B7: AUG never plays interval 7. Strong positions take the root or octave. The #5 (ALT_FIFTH)
  and the third go on weak positions only. MINMAJ plays its maj7 (11) only on weak positions,
  and only as a passing note into the root of the next slot or back to the root. A locrian
  tonic (dim) follows B4: root on strong positions, and never interval 7.

Arp. Its pool is the stated tones plus `add_mask[r]` (with V3 applied). At the same richness
as the chords part this is the pitch-class set the chords part plays, including richness
tensions. The arp plays non-TENSION tones on steps that fall on a beat, and tensions on the
other steps. Its register is above the chord voicing, up to C6 (84). The pool never contains
interval 7 on AUG, HDIM or DIM7, because add_mask never adds a fifth. The arp spells an
augmented chord's #5 and never its natural fifth.

Lead (no generated notes yet). It may use lead_mask notes freely. Notes on avoid steps are
only passing notes: at most a 16th long, never on a beat, never as the last note of a slot.
The lead places a stated chord tone on a slot's first beat. It obeys V4 (sus) and never holds
a note one semitone above a tone the chords part is sounding.

## 11. Test vectors

Bytes are b0 b1 b2 b3 in hex. Tones are stated pcs in frame order. Each test is a one-slot
loop unless a next slot is given. I recomputed every row from sections 2 and 4.

| # | Key | Mode | Bytes | Root | Tones | Symbol | Numeral |
|---|---|---|---|---|---|---|---|
| 1 | C | maj | 40 00 00 00 | 0 | 0 4 7 11 | Cmaj7 | Imaj7 |
| 2 | C | maj | 41 00 00 00 | 2 | 2 5 9 0 | Dm7 | ii7 |
| 3 | C | maj | 42 00 00 00 | 4 | 4 7 11 2 | Em7 | iii7 |
| 4 | C | maj | 43 00 00 00 | 5 | 5 9 0 4 | Fmaj7 | IVmaj7 |
| 5 | C | maj | 44 00 00 00 | 7 | 7 11 2 5 | G7 | V7 |
| 6 | C | maj | 45 00 00 00 | 9 | 9 0 4 7 | Am7 | vi7 |
| 7 | C | maj | 46 00 00 00 | 11 | 11 2 5 9 | Bm7b5 | viiø7 |
| 8 | A | min | 40 00 00 00 | 9 | 9 0 4 7 | Am7 | i7 |
| 9 | A | min | 41 00 00 00 | 11 | 11 2 5 9 | Bm7b5 | iiø7 |
| 10 | A | min | 42 00 00 00 | 0 | 0 4 7 11 | Cmaj7 | bIIImaj7 |
| 11 | A | min | 43 00 00 00 | 2 | 2 5 9 0 | Dm7 | iv7 |
| 12 | A | min | 44 00 00 00 | 4 | 4 8 11 2 | E7 | V7 |
| 13 | A | min | 45 00 00 00 | 5 | 5 9 0 4 | Fmaj7 | bVImaj7 |
| 14 | A | min | 46 00 00 00 | 7 | 7 11 2 5 | G7 | bVII7 |
| 15 | A | min | 04 00 00 00 | 4 | 4 7 11 | Em | v |
| 16 | A | min | 00 00 00 00 | 9 | 9 0 4 | Am | i |
| 17 | C | maj | 00 00 00 00 | 0 | 0 4 7 | C | I |
| 18 | C | maj | 06 00 00 00 | 11 | 11 2 5 | Bdim | vii° |
| 19 | C | maj | 21 04 00 00 | 2 | 2 4 9 | Dsus2 | IIsus2 |
| 20 | C | maj | 24 05 00 00 | 7 | 7 0 2 | Gsus4 | Vsus4 |
| 21 | E | min | 20 06 00 00 | 4 | 4 11 | E5 | I5 |
| 22 | A | min | 36 22 00 00 | 8 | 8 11 2 5 | G#dim7 | vii°7 |
| 23 | C | maj | 64 05 00 00 | 7 | 7 0 2 5 | G7sus4 | V7sus4 |
| 24 | C | maj | 00 18 00 00 | 0 | 0 4 7 9 | C6 | I6 |
| 25 | D | dor | 00 18 00 00 | 2 | 2 5 9 11 | Dm6 | i6 |
| 26 | C | maj | 40 00 01 00 | 0 | 0 4 7 11 2 | Cmaj9 | Imaj9 |
| 27 | C | maj | 03 00 01 00 | 5 | 5 9 0 7 | Fadd9 | IVadd9 |
| 28 | C | maj | 44 00 01 00 | 7 | 7 11 2 5 9 | G9 | V9 |
| 29 | C | maj | 00 18 01 00 | 0 | 0 4 7 9 2 | C6/9 | I6/9 |
| 30 | A | min | 00 00 01 00 | 9 | 9 0 4 11 | Amadd9 | iadd9 |
| 31 | C | maj | 23 01 00 00 | 5 | 5 8 0 | Fm | iv |
| 32 | C | maj | 0D 00 00 00 | 8 | 8 0 3 | Ab | bVI |
| 33 | C | maj | 0E 00 00 00 | 10 | 10 2 5 | Bb | bVII |
| 34 | C | maj | 0A 00 00 00 | 3 | 3 7 10 | Eb | bIII |
| 35 | C | maj | 4E 00 00 00 | 10 | 10 2 5 8 | Bb7 | bVII7 |
| 36 | C | maj | 4D 00 00 00 | 8 | 8 0 3 7 | Abmaj7 | bVImaj7 |
| 37 | C | maj | 09 00 00 00 | 1 | 1 5 8 | Db | bII |
| 38 | C | maj | 13 00 00 00 | 6 | 6 9 0 | F#dim | #iv° |
| 39 | C | maj | 24 01 00 00 | 7 | 7 10 2 | Gm | v |
| 40 | A | min | 24 00 00 00 | 4 | 4 8 11 | E | V |
| 41 | A | min | 23 00 00 00 | 2 | 2 6 9 | D | IV |
| 42 | A | min | 20 00 00 00 | 9 | 9 1 4 | A | I |
| 43 | C | maj | 21 08 00 00 | 2 | 2 6 9 0 | D7 | V7/V |
| 44 | C | maj | 22 08 00 00 | 4 | 4 8 11 2 | E7 | V7/vi |
| 45 | C | maj | 25 08 00 00 | 9 | 9 1 4 7 | A7 | V7/ii |
| 46 | C | maj | 09 08 00 00 | 1 | 1 5 8 11 | Db7 | subV7 |
| 47 | C | maj | 00 08 00 00 | 0 | 0 4 7 10 | C7 | V7/IV |
| 48 | C | maj | 00 00 00 04 | 0 | 0 4 7; bass 4 | C/E | I/3 |
| 49 | C | maj | 04 00 00 04 | 7 | 7 11 2; bass 11 | G/B | V/3 |
| 50 | C | maj | 00 00 00 02 | 0 | 0 4 7; bass 2 | C/D | I/2 |
| 51 | C | maj | 45 00 00 0A | 9 | 9 0 4 7; bass 7 | Am7/G | vi7/7 |
| 52 | Eb | maj | 0D 00 00 00 | 11 | 11 3 6 | Cb | bVI |
| 53 | E | maj | 23 01 00 00 | 9 | 9 0 4 | Am | iv |
| 54 | Bb | maj | 21 08 00 00 | 0 | 0 4 7 10 | C7 | V7/V |
| 55 | G | mix | 06 00 00 00 | 5 | 5 9 0 | F | bVII |
| 56 | G | mix | 46 00 00 00 | 5 | 5 9 0 4 | Fmaj7 | bVIImaj7 |
| 57 | G | mix | 40 00 00 00 | 7 | 7 11 2 5 | G7 | I7 |
| 58 | D | dor | 43 00 00 00 | 7 | 7 11 2 5 | G7 | IV7 |
| 59 | D | dor | 44 00 00 00 | 9 | 9 1 4 7 | A7 | V7 |
| 60 | A | min | 44 00 02 00 | 4 | 4 8 11 2 5 | E7(b9) | V7(b9) |
| 61 | C | maj | 00 00 80 00 | 0 | 0 4 | C(no5) | I(no5) |
| 62 | C | maj | 44 00 21 00 | 7 | 7 11 2 5 9 4 | G13 | V13 |
| 63 | C | maj | 03 00 00 00 | 5 | 5 9 0 | F | IV |
| 64 | C | maj | 05 00 00 00 | 9 | 9 0 4 | Am | vi |
| 65 | C | maj | 02 00 00 00 | 4 | 4 7 11 | Em | iii |
| 66 | D | dor | 00 00 00 00 | 2 | 2 5 9 | Dm | i |
| 67 | E | phr | 41 00 00 00 | 5 | 5 9 0 4 | Fmaj7 | bIImaj7 |
| 68 | C | lyd | 03 00 00 00 | 6 | 6 9 0 | F#dim | #iv° |
| 69 | C | lyd | 41 00 00 00 | 2 | 2 6 9 0 | D7 | II7 |
| 70 | A | hmin | 40 00 00 00 | 9 | 9 0 4 8 | Am(maj7) | i(maj7) |
| 71 | A | hmin | 41 00 00 00 | 11 | 11 2 5 9 | Bm7b5 | iiø7 |
| 72 | A | hmin | 42 00 00 00 | 0 | 0 4 8 11 | Cmaj7#5 | bIII+maj7 |
| 73 | A | hmin | 43 00 00 00 | 2 | 2 5 9 0 | Dm7 | iv7 |
| 74 | A | hmin | 44 00 00 00 | 4 | 4 8 11 2 | E7 | V7 |
| 75 | A | hmin | 45 00 00 00 | 5 | 5 9 0 4 | Fmaj7 | bVImaj7 |
| 76 | A | hmin | 46 00 00 00 | 8 | 8 11 2 5 | G#dim7 | vii°7 |
| 77 | A | mmin | 40 00 00 00 | 9 | 9 0 4 8 | Am(maj7) | i(maj7) |
| 78 | A | mmin | 41 00 00 00 | 11 | 11 2 6 9 | Bm7 | ii7 |
| 79 | A | mmin | 42 00 00 00 | 0 | 0 4 8 11 | Cmaj7#5 | bIII+maj7 |
| 80 | A | mmin | 43 00 00 00 | 2 | 2 6 9 0 | D7 | IV7 |
| 81 | A | mmin | 44 00 00 00 | 4 | 4 8 11 2 | E7 | V7 |
| 82 | A | mmin | 45 00 00 00 | 6 | 6 9 0 4 | F#m7b5 | viø7 |
| 83 | A | mmin | 46 00 00 00 | 8 | 8 11 2 6 | G#m7b5 | viiø7 |
| 84 | B | loc | 40 00 00 00 | 11 | 11 2 5 9 | Bm7b5 | iø7 |
| 85 | B | loc | 41 00 00 00 | 0 | 0 4 7 11 | Cmaj7 | bIImaj7 |
| 86 | B | loc | 42 00 00 00 | 2 | 2 5 9 0 | Dm7 | biii7 |
| 87 | B | loc | 43 00 00 00 | 4 | 4 7 11 2 | Em7 | iv7 |
| 88 | B | loc | 44 00 00 00 | 5 | 5 9 0 4 | Fmaj7 | bVmaj7 |
| 89 | B | loc | 45 00 00 00 | 7 | 7 11 2 5 | G7 | bVI7 |
| 90 | B | loc | 46 00 00 00 | 9 | 9 0 4 7 | Am7 | bvii7 |
| 91 | B | loc | 00 00 00 00 | 11 | 11 2 5 | Bdim | i° |
| 92 | A | hmin | 02 00 00 00 | 0 | 0 4 8 | Caug | bIII+ |
| 93 | A | hmin | 04 00 00 00 | 4 | 4 8 11 | E | V |
| 94 | A | mmin | 00 00 00 00 | 9 | 9 0 4 | Am | i |
| 95 | A | hmin | 20 00 00 00 | 9 | 9 1 4 | A | I |
| 96 | A | mmin | 0D 00 00 00 | 5 | 5 9 0 | F | bVI |
| 97 | B | loc | 20 01 00 00 | 11 | 11 2 6 | Bm | i |
| 98 | B | loc | 14 00 00 00 | 6 | 6 9 1 | F#m | v |
| 99 | C | 9 (invalid) | 00 00 00 00 | 0 | 0 4 7 | C | I (SC_HF_INVALID set) |

Tests 70 to 99 are for modes 6..8 and were recomputed the same way. 95 is an explicit major
tonic. 96 to 98 are borrow results from 5.2: melodic minor degree 6, and locrian degrees 1
and 5. 96 and 98 resolve S through the extended search in 4.2 (S = minor). In 98, F#
spells from letter F because the B locrian tonic letter plus 4 gives F.

Tests 1 and 7 are the two cases the current engine gets wrong. Every chord type is covered:
17, 16, 18, 19, 20, 21, 1, 5, 2, 7, 22, 23, 24 and 25.

Richness. Each column lists the pcs in add_mask, in ascending interval order above the root.

| R | Test | Pin | Next | Scale | r0 | r1 | r2 | r3 | r4 |
|---|---|---|---|---|---|---|---|---|---|
| 1 | 17 C | - | - | ION | - | 2 | 11 | 2 11 | 2 9 11 |
| 2 | 17 C | top_tone 0 | - | ION | - | 9 | 9 | 2 9 | 2 9 |
| 3 | 63 F | - | - | LYD | - | 7 | 4 | 7 4 | 7 11 4 |
| 4 | 5 G7 | - | 17 C | MIX | - | - | - | 9 | 9 4 |
| 5 | 12 E7 | - | 16 Am | PHD | - | - | - | 5 | 5 0 |
| 6 | 46 Db7 | - | 17 C | LDOM | - | - | - | 3 | 3 7 10 |
| 7 | 64 Am | - | - | AEO | - | 11 | 7 | 11 7 | 11 2 7 |
| 8 | 65 Em | - | - | PHR | - | 9 | 2 | 9 2 | 9 2 |
| 9 | 18 Bdim | - | - | LOC | - | - | 9 | 4 9 | 4 7 9 |
| 10 | 20 Gsus4 | - | 17 C | MIX | - | 9 | 5 | 9 5 | 9 4 5 |
| 11 | 66 Dm (dor) | - | - | DOR | - | 4 | 0 | 4 0 | 4 7 0 |
| 12 | 27 Fadd9 | - | - | LYD | - | - | 4 | 4 | 11 4 |
| 13 | 70 Am(maj7) | - | - | HMIN | - | - | - | 11 | 11 2 |
| 14 | 72 Cmaj7#5 | - | - | ION5 | - | - | - | 2 | 2 |
| 15 | 92 Caug | - | - | ION5 | - | 2 | 11 | 2 11 | 2 11 |
| 16 | 94 Am (mmin) | - | - | MELM | - | 11 | 8 | 11 8 | 11 2 8 |
| 17 | 91 Bdim (loc) | - | - | LOC | - | - | 9 | 4 9 | 4 7 9 |
| 18 | 30 Amadd9 | - | - | AEO | - | - | 7 | 7 | 2 7 |
| 19 | Am9, A min, 40 00 01 00 | - | - | AEO | - | - | - | - | 2 |
| 20 | Cadd9, C maj, 00 00 01 00 | top_tone 0 | - | ION | - | - | 9 | 9 | 9 |
| 21 | Cadd11, C maj, 00 00 08 00 | - | - | ION | - | 2 | 11 | 2 11 | 2 11 |
| 22 | G7 with 13, C maj, 44 00 20 00 | - | 17 C | MIX | - | 9 | 9 | 9 | 9 |

R5 at r4 also drops B (V3). R12 has k = 1, so its r1 is rung 1, whose 9 is stated. R18 to R22
cover level 0 and the "already stated" rule in 9.3. In R21, k = 1. In R22, k = 4.

## 12. Migration from the current sc_chord

Old fields: root (absolute pc), quality {MAJOR, MINOR, SUS4, DIM}, extension {NONE, 7, ADD9}.
Set key_mode = major and keep key_root.

1. `rel = (root - key_root) mod 12`. Map rel 0..11 to (degree, accidental): (0,0) (1,b) (1,0)
   (2,b) (2,0) (3,0) (3,#) (4,0) (5,b) (5,0) (6,b) (6,0).
2. The old quality maps to T: maj, min, sus4, dim. If T equals the auto triad (4.3) for that
   degree and accidental, set triad_explicit = 0. Otherwise set 1 and the triad field = T.
3. Extension NONE gives no seventh. ADD9 sets tension bit 9. EXT_7 gives L = dim7 if T = dim,
   else b7, which is exactly the old sound. If the auto seventh (4.4) equals L, set
   seventh_auto = 1. Otherwise store L explicitly.
4. Copy push, top_tone, top_octave and length. The old tone order (root, third or sus, fifth,
   extension) is the new frame order, so top_tone keeps its meaning. Set richness 0 on all
   parts.

Migrated songs sound identical. Only new input uses the fixed diatonic seventh.

The demo song (key C) converts as follows:

| Old | rel | New bytes | Symbol |
|---|---|---|---|
| A minor, none | 9 | 05 00 00 00 | Am |
| F major, add9 | 5 | 03 00 01 00 | Fadd9 |
| C major, none | 0 | 00 00 00 00 | C |
| G major, 7 | 7 | 44 00 00 00 | G7 |

`test_chords.c` keeps its expectations through the migration function. Its old-format tone
checks should become frame tests built from section 11.

## 13. Open questions (each has a default so work is not blocked)

1. **Grid symbol limit of 9 characters.** This assumes 8-pixel glyphs in a 5-cell slot. The
   interaction designer should confirm it against the grid layout. Only 6.6 changes.
2. **Automatic m6 on a dorian tonic.** Recommended: no. Richness always adds b7 on minor
   chords, and m6 is one stated step away.
3. **Phrygian V7 through the harmonic-V rule.** Recommended: no (4.5). The borrow button gives
   V, and Up then gives V7.
4. **Spelling of `madd9`.** Some readers expect `m(add9)`. Recommended: `madd9`, which is
   shorter and unambiguous.
5. **Level 2 or 3 for jazz and gospel.** Their comping hits play the shell (third and seventh).
   At level 2 a plain triad gains its seventh, so those hits have two notes where levels 0 and 1
   have three, and stated sevenths gain nothing. Level 3 adds a ninth and brings the third note
   back. The default is 2 (9.4). This needs the user's ear.
