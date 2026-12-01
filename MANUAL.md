# EMPYREAN manual

EMPYREAN starts playing as soon as it boots: the world you left it in rises out of silence and keeps changing
by itself. You play over it on the keys, shape it with the knobs, and move between worlds with PRESET.

## The worlds

Each world has its own mode, key, drone colour, texture, event instrument, and its own saved set of all 32 knobs
(including which engine is on the keys).

| World | Mode | Texture | Events | Keys | Character |
| --- | --- | --- | --- | --- | --- |
| AURORA | F Lydian | singing air | glass bells | PAD | bright, open add9 chords, heavy shimmer |
| HALCYON | Eb Ionian | sea | soft glass | PAD | warm major, slow waves |
| CATHEDRAL | D Dorian | singing air | choir swells | CHOIR | huge hall, minor sevenths |
| TUNDRA | A Aeolian | wind | plucks | PLUCK | cold sus chords, gusts, long echoes |
| MONSOON | G pentatonic | rain | plucks | TINES | busy, gentle, wet |
| EMBER | Bb Mixolydian | embers | tines | TINES | warm crackle, worn tape |
| NEBULA | E Lydian augmented | singing air | high glass | GLASS | clustered, drifting, all shimmer |
| ABYSS | C Phrygian | sea | low tines | BOWED | deep, dark, distant hits |
| VOID | B Phrygian dominant | deep rumble | bowed swells | BOWED | dread clusters, cinematic hits |

What the atmosphere does: a chord progression walks the world's mode (each world weights the chords it favours),
four drone voices glide to the new chord by voice-leading, a sine sub follows the root, and sometimes a swell opens
the drones over a chord. The key can move (each world has its own moves and how often). Events arrive at random:
single notes from the chord or scale, and sometimes a short phrase. Darker worlds add cinematic hits on chord
changes. The texture follows the chord too: the singing air resonates at the chord's tones.

## The score

Each world plays as a film cue by itself; the keys are an extra on top.

- **The arc.** Over a few minutes (2 to 6, shorter with EVOLVE up) each world moves through CALM, RISING, PEAK
  and FADING, then begins again. The drones open and grow, events thicken, the shimmer blooms and the sub deepens
  toward the peak. The header shows where the arc is.
- **The theme.** Each world composes a short melody of its own and keeps returning to it, whole or as a fragment,
  on whatever chord is sounding, now and then with a note changed. It returns more often as the arc rises, and
  often changes when a new arc begins.
- **The pulse.** A soft ostinato on the chord's tones (glass, piano tines or plucks, by world) enters as the arc
  rises and leaves as it fades; it changes its figure when the key changes. CATHEDRAL has none.
- **The halo.** The chord's upper tones two octaves up, each breathing at its own pace, strongest at the peak.
- **Into the changes.** While the arc is up, a noise riser and a reversed swell lead into chord changes.
- **At the peak.** The dark worlds (ABYSS, VOID, and sometimes TUNDRA, CATHEDRAL, EMBER) hit it with a braam;
  the others bring in the theme.
- **Movement.** The drones drift slowly across the stereo field (WIDTH sets how far).

When you play, the atmosphere steps back a few dB to make room for the keys, and comes back over a second or two
when you stop. The keys have their own limiter, so a hard chord doesn't pump the background. Every world plays
at the same loudness.

## The panel

| Control | Does |
| --- | --- |
| PRESET | the world. The old one fades out (about a second), the new one fades in; the reverb's tail carries over |
| ALGO | the engine on the keys: PAD, GLASS, CHOIR, BOWED, PLUCK, TINES |
| SELECT | the knob page, in turn |
| K1..K4 | the page's four knobs (turned fast: bigger steps) |
| HOME | page PERFORM |
| EDIT | page VOICE |
| ENV | page ENVELOPE |
| LFO | page MOTION |
| FX | page ECHOES; press again for HALL |
| GLO | page ATMOS |
| ARP | BLOOM on / off, and its page |
| PLAY | the atmosphere on / off (it fades; the keys still play). Green while on |
| REC | FREEZE: the reverb holds what is in it, forever, and takes nothing new. Play over a frozen cloud |
| SEL | scale LOCK on / off |
| SEQ | a new chord now (sometimes a new key). Held a second: MUTATE, the world's atmosphere knobs nudged at random |
| SAVE | saves every world's knobs, the world, the octave, LOCK and BLOOM. Held 1.5 s: this world back to its factory knobs |
| OCT- / OCT+ | the keys' octave, -2 .. +2 |
| MASTER | volume |

SAVE is lit while something has changed since the last save.

## The keys

**LOCK on** (the default): the white keys walk the world's scale upward from its key, so any white key is right.
The black keys play the chord the atmosphere is holding now, its tones upward: when the harmony moves, they move
with it. While LOCK is on, the keys of the current chord glow dimly.

**LOCK off**: chromatic, F3 to G5, as printed.

Velocity and pressure work on every engine: harder is brighter; pressing into a held key opens the filter, adds
FM depth or vibrato. Notes also go out over USB MIDI (channel 1, with poly pressure).

**MIDI in** (USB or the TRS jack) plays the keys' engine chromatically. CC 1 sets TONE, CC 74 sets BRIGHT,
CC 120 / 123 release everything.

## The engines

| Engine | What | TONE | CHAR |
| --- | --- | --- | --- |
| PAD | two detuned saws and a sub, low-pass | filter | detune and sub |
| GLASS | two-operator FM bell, a detuned twin | FM depth and its decay | the modulator's ratio (1, 2, 3, 3.5, 4, 5, 7, 9) |
| CHOIR | two saws through two vowel formants | the vowel: oo, oh, ah, eh, ee | breath |
| BOWED | saws with vibrato, a body resonance | brightness | bow noise |
| PLUCK | a Karplus-Strong string | brightness of the pluck and the string | how long it rings (0.6 to 14 s) |
| TINES | an electric-piano FM tine | the bark | the high tine |

## The pages

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| PERFORM | EVOLVE: how long each chord lasts (48 s .. 4 s), how fast the drones glide, how long the arc is | DENSITY: events, the theme and the pulse (fully left: none) | BRIGHT: every filter in the atmosphere | SPACE: the reverb, up to wet-led |
| VOICE | ENGINE | TONE | CHAR | LEVEL of the keys |
| ENVELOPE | ATTACK 2 ms .. 8 s | DECAY 20 ms .. 12 s | SUSTAIN | RELEASE 20 ms .. 16 s |
| MOTION | DRIFT: pitch drift of the drones | MOTION: filter movement | RATE: its speed | WIDTH: stereo |
| ECHOES | SHIMMER: the reverb fed back an octave up | DELAY: send to the tape delay | TIME 60 .. 480 ms (a change bends the pitch, as tape) | FEEDBK |
| HALL | SIZE: the reverb's decay, 1.5 .. 45 s | DAMP | CHORUS on the keys | TAPE: wow and flutter, darker repeats |
| ATMOS | DRONE | TEXTURE | EVENTS | SUB |
| BLOOM | RATE: 1.2 s .. 80 ms a step, never quite on a grid | SPREAD: 0 .. 3 octaves | GATE: short to long overlapping | CHANCE: rests |

## BLOOM

With BLOOM on, held keys don't sound by themselves: they become the material of a slow, humanised arpeggio. Each
step picks one held note at random, perhaps an octave or three up, plays it with the keys' engine and envelope,
and lets it ring for GATE. Hold a chord and let it bloom; add and lift notes to steer it. With FREEZE and a long
SIZE this builds clouds.

## The screen

The top line shows the world and the chord as a numeral (i, IV, ii o ...), then the key, mode, texture and where
the arc is (CALM, RISING, PEAK, FADING), and LOCK / BLOOM / FRZ. The sky shows the four drones as ribbons at their pitch, as bright as they breathe; events
rise as sparks where they were panned; the keys' voices stand as columns of light. A hairline at the sky's foot
is the output level (white when the limiter works). The bottom is the page: four knobs with their values in
real units, then the volume, the CPU load, and ATMOSPHERE.

When the render nears its budget, the footer shows VOICES n (the keys' polyphony lowered) and then ECO (fewer
event voices, no chorus). They return by themselves when there is room.

## Tips

- Turn SPACE and SIZE up, DENSITY down, and play PAD or CHOIR with a long attack: film score.
- In TUNDRA, BLOOM on, SPREAD up, DELAY up: frozen wind chimes.
- SEQ to move the harmony when you want it to move; EVOLVE fully left to stay on a chord a long time.
- FREEZE a chord, then switch world: the frozen cloud stays while the new world rises under it.
- PLAY off leaves only the keys and the effects, for playing the engines alone.
