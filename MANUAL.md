# EMPYREAN manual

EMPYREAN starts playing as soon as it boots: the world you left it in rises out of silence and keeps changing
by itself. You play over it on the keys, shape it with the knobs, and move between worlds with PRESET.

## The worlds

Fourteen worlds. Each has its own mode, key, drone colour, texture, event instrument, and its own saved set of all 40 knobs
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
| RAGA | D Kafi | singing air | sitar | SITAR | a tanpura always turning (Pa, Sa, Sa, Sa), the harmony at home, the sitar's alap |
| OCHRE | E minor pentatonic | wind | kalimba | DIDGE | red desert: low drones, the didgeridoo's pulse as the arc rises |
| LOTUS | A In scale | singing air | singing bowls | SHAKU | a temple garden: bowls, a handpan's pulse, the shakuhachi's theme |
| NOCTURNE | F Dorian | rain | piano tines | SAX | a city at night: the violin's theme, a saxophone on the keys |
| RAGNAROK | E Phrygian | fire | bells tolling far off | GROWL | the end of the world: gritty saw drones and a heavy sub, a dark choir's theme, braams and risers, the growl wobbling at the peak; on the screen ash falls and lightning strikes on the hits |

What the atmosphere does: a chord progression walks the world's mode (each world weights the chords it favours),
four drone voices glide to the new chord by voice-leading, a sine sub follows the root, and sometimes a swell opens
the drones over a chord. The key can move (each world has its own moves and how often). Events arrive at random:
single notes from the chord or scale, and sometimes a short phrase. Darker worlds add cinematic hits on chord
changes. The texture follows the chord too: the singing air resonates at the chord's tones.

## The score

Each world plays as a film cue by itself; the keys are an extra on top.

- **The arc.** Over a few minutes (2 to 6, shorter with EVOLVE up) each world moves through CALM, RISING, PEAK
  and FADING, then begins again. The drones open and grow, the shimmer blooms and the sub deepens
  toward the peak. The header shows where the arc is.
- **The theme.** Each world composes a short melody of its own and returns to it every minute or two, mostly as a
  fragment of three or four notes, on whatever chord is sounding, now and then with a note changed. It often
  changes when a new arc begins.
- **The pulse.** At the peak of about half the arcs, a soft ostinato in quarter notes on the chord's tones (glass,
  piano tines or plucks, by world); it leaves as the arc fades. CATHEDRAL has none. RAGA's
  tanpura always turns: it is that world's drone.
- **The halo.** The chord's upper tones two octaves up, each breathing at its own pace, strongest at the peak.
- **Into the changes.** While the arc is up, a noise riser and a reversed swell lead into chord changes.
- **At the peak.** The dark worlds (ABYSS, VOID, and sometimes TUNDRA, CATHEDRAL, EMBER) hit it with a braam;
  the others bring in the theme.
- **Movement.** The drones drift slowly across the stereo field (WIDTH sets how far).
- **Variations.** Each world has a second mode and texture (AURORA: Ionian and sea, VOID: Locrian and wind, RAGA: Bhairavi and embers ...).
  Some arcs begin in them: the new mode arrives on the next chord, the texture crossfades. The header shows the
  mode and texture sounding now.

## Changing world

Turning PRESET morphs: the atmosphere dips to about half (never to silence), the drones glide from where they are
into the new world's chord, the texture crossfades, and the new world takes up its arc about where the old one was.
The reverb's tail carries the old world under the new one.

## Grains

A cloud of eight grains reads the tape delay's memory (its last half second, both sides). With GRAIN's AMOUNT up,
the whole atmosphere goes onto the tape too, so the grains re-sing the world, not only what you play. The tape's
own echoes come back only as far as DELAY sends them.

- **AMOUNT**: how loud the cloud is (it also goes into the reverb).
- **SIZE**: each grain's length, 20 to 220 ms.
- **SPRAY**: how many overlap and how far back in the tape they reach.
- **PITCH**: what the grains may do, each step adding to the last: UNISON, +DOWN (an octave down), +UP (an octave
  up), +REVERSE.

**CAPTURE**: hold REC a second. The tape stops taking new sound and the grains keep re-singing what it holds
(REC blinks, the header shows CAPT). Tap REC to let it go. A short tap of REC is still FREEZE for the reverb, and
the two together hold everything.

When you play, the atmosphere steps back a few dB to make room for the keys, and comes back over a second or two
when you stop. The keys have their own limiter, so a hard chord doesn't pump the background. Every world plays
at the same loudness.

## The panel

| Control | Does |
| --- | --- |
| PRESET | the world. The old one fades out (about a second), the new one fades in; the reverb's tail carries over |
| ALGO | the engine on the keys: PAD, GLASS, CHOIR, BOWED, PLUCK, TINES, VIOLIN, SITAR, SAX, DIDGE, BOWL, HANDPAN, SHAKU, KALIMBA |
| SELECT | TAPE: the world's speed, a semitone a click, from -24 (a quarter speed) to +12 (double). Hold SEL while turning: 5 cents a click |
| K1..K4 | the page's four knobs (turned fast: bigger steps) |
| HOME | page PERFORM |
| EDIT | page VOICE |
| ENV | page ENVELOPE |
| LFO | page MOTION |
| FX | page ECHOES; press again for HALL, again for GRAIN |
| GLO | page ATMOS |
| ARP | BLOOM on / off, and its page |
| PLAY | the atmosphere on / off (it fades; the keys still play). Green while on |
| REC | tap: FREEZE, the reverb holds what is in it, forever, and takes nothing new. Hold a second: CAPTURE, the grains' tape holds what it has (tap again to let go) |
| SEL | scale LOCK on / off (when let go, unless SELECT turned while it was held) |
| SEQ | the modulation pages in turn: VCF, FUNCTION, SEQ A, SEQ B, CLOCK. Held a second: a new chord now (sometimes a new key). Held on to 3 s: MUTATE, the world's atmosphere knobs nudged at random |
| SAVE | tap: the FILTER dive (the whole world glides into the filter; tap again and it glides open), and its page. Hold 1.5 s: save every world's knobs, the world, the octave, LOCK and BLOOM. Hold on to 4 s: this world back to its factory knobs |
| OCT- / OCT+ | the keys' octave, -2 .. +2 |
| MASTER | volume |

SAVE is lit while the filter has dived. (Saving is held, not tapped: each save to the FM-1's flash silences the sound
for a few milliseconds, so it never happens by itself.)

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
| VIOLIN | a bowed string: the bow's rasp at each slip, the bridge's ring, a vibrato that arrives late; pressure is bow pressure | brightness | bow noise |
| SITAR | a plucked string on a jawari bridge (it buzzes while loud) with three sympathetic strings tuned to the chord | brightness | the buzz |
| SAX | a reed and a cone: brighter as the breath grows, breath at the start; pressure growls | brightness | breath |
| DIDGE | a didgeridoo, always in its own low register (50 .. 100 Hz) whatever key: lips' buzz, a moving mouth, breath | the mouth's colour | how fast the mouth moves |
| BOWL | a singing bowl: partials in beating pairs, ringing up to ~20 s | the upper partials | how long it rings |
| HANDPAN | soft tuned steel: fundamental, octave, fifth, a shimmering twin | the upper partials | how long it rings |
| SHAKU | a shakuhachi: breath, a chiff, a bend up into each note; pressure: more air and vibrato | the 2nd harmonic | breath |
| KALIMBA | a thumb piano: a bright, quick tine over a warm note | the tine | how long it rings |
| GROWL | a dubstep bass, an octave down: two saws and an FM growl through a resonant lowpass that wobbles on the world's tempo (its CLOCK page's TEMPO), driven hard, a vowel talking with it, a clean sine under it; pressure: opens it further | how far it opens, and how dirty | the wobble: 1/2, 1/4, 1/8, 1/8T, 1/16 of the beat, locked to the grid |

## The pages

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| PERFORM | EVOLVE: how long each chord lasts (48 s .. 4 s), how fast the drones glide, how long the arc is | DENSITY: events, the theme and the pulse (fully left: none) | BRIGHT: every filter in the atmosphere | SPACE: the reverb, up to wet-led |
| VOICE | ENGINE | TONE | CHAR | LEVEL of the keys |
| ENVELOPE | ATTACK 2 ms .. 8 s | DECAY 20 ms .. 12 s | SUSTAIN | RELEASE 20 ms .. 16 s |
| MOTION | DRIFT: pitch drift of the drones | MOTION: how far the LFO moves the drones' brightness, and the dive's cutoff (up to +-2.5 octaves) | RATE: the LFO's speed, 50 s .. 0.5 s a cycle | WIDTH: stereo |
| ECHOES | SHIMMER: the reverb fed back an octave up | DELAY: send to the tape delay | TIME 60 .. 480 ms (a change bends the pitch, as tape) | FEEDBK |
| HALL | SIZE: the reverb's decay, 1.5 .. 45 s | DAMP | CHORUS on the keys | TAPE: wow and flutter, darker repeats |
| ATMOS | DRONE | TEXTURE | EVENTS | SUB |
| BLOOM | RATE: 1.2 s .. 80 ms a step, never quite on a grid | SPREAD: 0 .. 3 octaves | GATE: short to long overlapping | CHANCE: rests |
| GRAIN | AMOUNT | SIZE: 20 .. 220 ms | SPRAY: overlap and reach | PITCH: UNISON, +DOWN, +UP, +REVERSE |
| FILTER | CUTOFF: where the dive goes, 60 Hz .. 12 kHz; there the MOTION LFO sweeps it, as deep as MOTION | RESO | GLIDE: how long the dive takes, 50 ms .. 8 s | TYPE: LP, LP>BP, BP, BP>HP, HP |
| VCF | CUTOFF 48 Hz .. 9 kHz | RESO: up to a singing peak (it saturates, never runs away) | DRIVE: into a soft clip, warm to torn | TARGET: OFF, LAYER, KEYS, MIX |
| FUNCTION | RISE 2 ms .. 4 s | FALL 5 ms .. 5 s | CURVE: LOG, LIN, EXP | DEPTH: how far it opens the VCF, up to 5 octaves |
| SEQ A | STEP 1..3: each step moves the cutoff, -18 .. +18 semitones | | | RATCH: x1 .. x4 retriggers in a step |
| SEQ B | STEP 1..3: each step picks the layer's note from the chord (ROOT, 3RD, 5TH, 7TH) and how hard the FUNCTION hits | | | RATCH: x1 .. x4 |
| CLOCK | TEMPO 40 .. 167 BPM (each world starts at its own) | DIV: 1/2, 1/4, 1/8, 1/8T, 1/16 (SEQ A; SEQ B runs at half) | CROSS: each sequencer's step adds ratchets to the other | LAYER: the layer's level |

## TAPE

SELECT runs the world as if off a tape at another speed. Its pitch and its time move together, as on a tape
machine: at -12 the drones, the sub, the halo, the textures, the events, the theme, the pulse and the layer all
sound an octave down, and the chords and the arc unfold at half speed; at +7 a fifth up and half as fast again.
A change glides, like a motor finding its speed, so turning it slowly is a tape slowing down. The keys and the
effects (delay, reverb, grains) stay at speed. With LOCK on the keys follow it in whole semitones, so they stay in
the world's key; the header shows the key moved, and T-7 (or T+5) while the tape is off speed. Hold SEL and turn
for 5-cent steps: a world slightly flat or sharp of the keys, the detuned wash of an old tape. TAPE is kept with
the settings (SAVE held) and holds across the worlds.

## The modulation

A driven, resonant filter (VCF) with its own looping envelope, after Maths: every step and every ratchet of two
3-step sequencers retriggers the FUNCTION from wherever it is, so it rises and falls in time with the world's
tempo, and the filter opens with it. SEQ A moves the cutoff step by step; SEQ B, at half speed, accents the
FUNCTION and picks the note. With CROSS up they push each other: a high step in one makes the other ratchet.

TARGET says what it all acts on. OFF (every world starts so): nothing. LAYER: a pulsing voice of its own (two
detuned saws and a sub on the chord tone SEQ B picks), its level breathing with the FUNCTION; turn LAYER up.
KEYS: your playing goes through the filter. MIX: the whole world does. Changing TARGET fades across, no click.

The worlds keep the instruments sparse on purpose: mostly drones and textures, a few distant notes, a theme
fragment now and then, a rhythmic pulse only at the peak of some arcs. The room is for your playing. Turn DENSITY
and EVENTS up for more of the world's own playing.

## BLOOM

With BLOOM on, held keys don't sound by themselves: they become the material of a slow, humanised arpeggio. Each
step picks one held note at random, perhaps an octave or three up, plays it with the keys' engine and envelope,
and lets it ring for GATE. Hold a chord and let it bloom; add and lift notes to steer it. With FREEZE and a long
SIZE this builds clouds.

## The screen

The top line shows the world and the chord as a numeral (i, IV, ii o ...), then the key, mode, texture and where
the arc is (CALM, RISING, PEAK, FADING), and LOCK / BLOOM / FRZ / CAPT / DIVE. The sky shows the four drones as ribbons at their pitch, as bright as they breathe; events
rise as sparks where they were panned; the keys' voices stand as columns of light. A hairline at the sky's foot
is the output level (white when the limiter works). On PERFORM the whole screen under the header is the world's scene: its own particles, moving as the world moves:
AURORA curtains of light, HALCYON calm motes, CATHEDRAL dust in shafts of light, TUNDRA snow, MONSOON rain and
its splashes, EMBER embers going up, NEBULA gas turning about a heart, ABYSS glowing plankton, VOID dust falling
into the dark, RAGA a mandala turning, OCHRE sand on the wind, LOTUS petals drifting down, NOCTURNE fireflies, RAGNAROK ash falling, and lightning on each braam and hit. The
sound drives them: each of the world's notes bursts out where it sounds, your keys send sparks up from their
columns, the arc's intensity thickens them and lights the horizon, FREEZE stops them in the air, TAPE slows or
speeds them, the dive dims them. The drones are ribbons across it, and the arc of the last minute is the land
along its foot. On the other pages the sky sits above the page's own moving picture: VOICE an oscilloscope of the keys; ENVELOPE its shape,
each voice riding it; MOTION the LFO; ECHOES the repeats walking away; HALL rings going out as big as the room;
ATMOS its four layers; BLOOM the held notes as petals; GRAIN the tape and the grains on it; FILTER and VCF their
response, moving; FUNCTION its trace with the triggers ticked; SEQ A / SEQ B the steps and their ratchets; CLOCK
the beat with A and B going round. The bottom is the page: four knobs with their values in
real units, then the volume, the CPU load, and ATMOSPHERE.

When the render nears its budget, the footer shows VOICES n (the keys' polyphony lowered) and then ECO (fewer
event voices, no chorus). They return by themselves when there is room.

## Tips

- Turn SPACE and SIZE up, DENSITY down, and play PAD or CHOIR with a long attack: film score.
- In TUNDRA, BLOOM on, SPREAD up, DELAY up: frozen wind chimes.
- SEQ to move the harmony when you want it to move; EVOLVE fully left to stay on a chord a long time.
- FREEZE a chord, then switch world: the frozen cloud stays while the new world rises under it.
- PLAY off leaves only the keys and the effects, for playing the engines alone.
