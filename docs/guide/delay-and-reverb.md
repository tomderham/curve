# Delay and Reverb

## Digital Delay

A rack digital delay of the 1980s, the kind on many records of the late '80s and '90s, or a clean one. Its output is stereo, from a mono or stereo input.

- **Model**, the buttons at the top left, sets what kind of delay it is. Each repeat goes back through the converters, so on 12-bit and 16-bit the repeats darken and gather grain as they go. Switching Model clears the repeats.
  - **12-bit** is an early-1980s unit: 12-bit converters behind a compander, so a faint noise rides on the repeats and follows their level, on a clock that slows for longer delays. Up to 1.6 s the band reaches 8 kHz, so each repeat is a little darker than the last; past that it narrows, to 6.5 kHz at 2 s and 3.3 kHz at 4 s, with some aliasing, and turning **Time** bends the repeats in pitch, as on tape.
  - **16-bit** is a late-1980s unit: 16-bit converters at 32 kHz, with a 14 kHz band; turning Time crossfades to the new delay.
  - **Clean** has no converters: full-range and noise-free.
- **Mode**, the buttons at the top right, sets where the repeats go. Switching Mode clears the repeats.
  - **Mono** sums the input and repeats it on both sides.
  - **Stereo** gives left and right a delay each; **Right** sets the right's time, from 25% to 200% of Time, up to 4 seconds; the time that gives shows beside its name.
  - **Ping-Pong** sums the input into the left, and each repeat crosses to the other side.
  - **Multi-Tap** hears one delay at 2 to 6 points (**Taps**) spread evenly across Time, alternately left and right; the last, in the center, feeds back. With Sync, Time at a half note and 4 taps gives eighth notes.
- **Time** sets the delay, from 2 ms to 4 seconds. With **Sync**, it's a note value at the host's tempo, and the time that gives shows beside its name; notes longer than 4 seconds stop at 4.
- **Feedback** sets how much of each repeat goes back in.
- **Hold**, a footswitch of its own beside the effect's, loops what's in the delay for as long as it's on, without it fading or darkening, and shuts the input out, for a loop to play over; Time stays as it was until you let go. With nothing in the delay yet, Hold waits for you to play, and loops the first stretch of Time from there. It isn't saved with your setup.
- **Reverse** plays each stretch of Time backwards, as the next is recorded, for the classic backwards-guitar sound; set Mix to 100% to hear only the reversed sound. What's fed back is reversed again, so with Feedback, alternate repeats play forwards. It isn't in Multi-Tap, and switching it clears the repeats.
- **Low Cut** and **High Cut** filter the repeats, again each time round, so with a lower High Cut each repeat is darker than the last; at the ends of their range they're off.
- **Drive** pushes the analog input stage into saturation, by up to 30 dB, with its level made up so your playing stays about as loud: the more Drive, the more the repeats saturate and sustain, and the quieter notes come up.
- **Duck** turns the repeats down while you play, by up to 24 dB, and lets them come back up as you stop, so a long delay doesn't bury your playing. It goes by how loud you've been playing, so there's no threshold to set. The repeats keep building up underneath, and what Hold loops ducks too. At 0, the default, it's off.
- **Rate** and **Depth** sweep the delay, for a chorus-like shimmer or a vibrato on the repeats. With **Filter Sweep**, they sweep a filter over the repeats instead, around 1 kHz and up to two octaves each way, for a talking, wah-like movement; Depth then shows as a percentage, and at 0% the filter holds still, for thin, telephone-like repeats.
- **Mix** sets the dry sound against the repeats, from dry to all repeats. Switched back on, the delay starts with no repeats.
- The window shows what you play, in gray, then the repeats: left above the line, right below, and darker as they lose treble.
- No latency. It uses little CPU, and almost none while there's no sound.

## Tape Echo

A tape echo with two models, chosen with the buttons at the top: **Three Heads**, whose playback heads combine into rhythmic patterns, and **Sliding Head**, with one head that slides to set the delay and a preamp that the dry sound goes through too. Switching between them starts with blank tape.

### Three Heads

A tape echo modeled on the circuit of a classic 1970s tape echo, the Roland RE-201 Space Echo, with three playback heads. A loop of tape runs past a record head and the three playback heads, and **Intensity** feeds what they play back onto the tape. Every pass goes through the tape again, so the repeats saturate, and darken as much as **Darkening** says, and the motor's speed wavers a little. The original's spring reverb isn't included.

![Tape Echo, set for a slapback](images/tape-echo@2x.png)

- **Input** sets the level onto the tape. At 50%, the default, a guitar at about −18 dBFS records about 11 dB above the tape's nominal level, so the echoes saturate a little; the lamp beside Input lights from 2 dB above nominal. Turn it up, or play harder, to saturate the tape more, which compresses and thickens the echoes; turn it down for cleaner ones. The dry sound stays clean far longer.
- **Mode** chooses the playback heads: **1**, **2** or **3** alone, or **2+3**, **1+2**, **1+3** or **1+2+3**. Head 2's echo comes almost twice as late as head 1's, and head 3's almost three times, so combinations give rhythmic patterns. As on the hardware, the selected heads are wired together, so with two or three each one is quieter, and the repeats don't run away sooner.
- **Repeat Rate** sets the tape's speed, and so the delay: head 1's echo from 153 ms down to 55 ms, head 3's from 454 ms down to 163 ms. It shows the shortest selected head's delay. The motor takes a second or two to reach a new speed, longer slowing down than speeding up, and the echoes already on the tape slide in pitch as it does, for the familiar tape-echo swoops. Faster is brighter: at slow speeds the tape loses more treble.
- **Intensity** sets how much of the playback goes back onto the tape, and so how many repeats. From about 92% (75% with Darkening at 100%) the repeats build up by themselves into a sustained, saturated howl, which the tape and the record amp hold in check. Turn Intensity down to bring it back, or move Repeat Rate while it runs.
- **Echo** sets the echoes' level. **Bass** and **Treble** cut or boost the echoes' lows and highs by about 11 dB, at 100 Hz and 5 kHz. They're flat at 0, the center, and change neither the dry sound nor what goes back onto the tape.
- **Tape Wear**, Curve's addition, goes from a well-kept loop at 0% to a worn one at 100%: more wow and flutter, darker repeats whose treble flickers as the tape's contact with the heads changes, and a deeper dip as the splice passes the heads, once per loop (every 10 to 27 seconds, with the speed). Even at 0% there's a little wow and flutter, as on a well-kept machine.
- **Darkening**, Curve's addition, sets how much each pass round the loop darkens and thins the repeats. At 0%, the default, the loop is nearly flat: the repeats keep their tone pass after pass, and the tape's saturation builds up in them. At 100% it's the circuit as drawn, where all the tape's treble loss and the coupling's bass loss are in the loop, so each repeat is darker and thinner than the last. The first echo sounds the same at any setting. Intensity's law changes with it, and is the circuit's at 100%.
- **Mix**, Curve's addition, sets the dry sound against the echoes. At 50%, the default, they're mixed as on the hardware. Lower fades the echoes out, to only the dry sound at 0%; higher fades the dry sound out, to only the echoes at 100%, as when the hardware's dry signal is cut off, which also makes them about 5 dB louder. When the Tape Echo is on a branch of its own, mixed back in beside the dry sound, set it to 100%.
- **Noise** adds the tape's hiss, which goes round the loop with the echoes.
- **Long**, as on later digital versions of this echo, runs the tape at half speed, so every delay doubles: head 1's echo from 306 ms down to 110 ms, head 3's from 908 ms down to 326 ms. The echoes are darker too, as slow tape loses more treble, about an octave's worth. Switched on or off, the motor glides to its new speed, and the echoes already on the tape slide down or up an octave. With Sync on, the note value sets the tape's speed, so Long is grayed out and does nothing.
- **Sync**, Curve's addition, follows the preset's tempo: Repeat Rate becomes a note value for head 2, from a whole note to a 32nd, including dotted notes and triplets, and head 1 plays at half of it and head 3 at one and a half. So at a quarter note, head 1 gives eighths, head 2 quarters and head 3 dotted quarters. The tape's speed can go well beyond the motor's range here, so the common note values fit at any tempo; a new tempo or note value glides the motor, as turning the knob does. A note value that would put head 3 beyond 4 seconds, or head 1 under 20 ms, is held at the limit, and the heads' delays turn orange and say min or max.
- The window's picture of the tape lights the heads that Mode selects, with each one's delay under it, as the settings give it; the motor may still be gliding there. Switched back on, the Tape Echo starts with blank tape.
- No latency. Multi-channel, each channel with its own tape, all driven by one motor so the stereo image stays put. It records at 8 times the sample rate, so it uses more CPU than most of the effects, but almost none while there's no sound.

### Sliding Head

A tape echo modeled on the circuit of another 1970s classic, the Maestro Echoplex EP-3. Its playback head stays put, and its record head slides along the tape to set the delay. The tape always runs at the same speed, so the echoes' tone doesn't change with the delay. The dry sound goes through the unit's preamp too, which adds a little warmth and clips only when it's driven very hard. The original's Sound on Sound isn't included.

![Tape Echo, with the sliding head](images/tape-echo-sliding-head@2x.png)

- **Echo Delay** sets the delay, from 80 to 800 ms. You can also drag the head along its scale in the window's picture. Moving it bends the pitch of the echoes: lower as the delay gets longer, higher as it gets shorter.
- **Echo Sustain** sets how many repeats. Each one is thinner and a little darker than the last. From about 70% they build up by themselves into a howl, which the tape and the amps hold in check; turn it down to bring them back, or slide the head while it runs.
- **Echo Volume** goes from only the dry sound at 0%, through both at 50%, where the echoes are nearly as loud as the dry sound, to only the echoes at 100%. The most useful settings are from about 10 to 30%. When the Tape Echo is on a branch of its own, mixed back in beside the dry sound, set it to 100%.
- **Record Level** sets the level onto the tape. The default, 71%, is where the hardware is set up to be; higher makes the echoes louder and dirtier, lower quieter and cleaner.
- **Bright** gives the preamp of the earlier units, which lifts the highs of the dry sound, by about 6 dB at 5 kHz, and of the echoes.
- **Tape Wear**, Curve's addition, adds wow and flutter and dulls the echoes. **Noise** adds the tape's hiss.
- **Sync**, Curve's addition, follows the preset's tempo: Echo Delay becomes a note value, and the head slides to it. It can go beyond the head's own range, from 40 ms to 2 seconds; a note value outside that is held at the limit, and the delay under the head turns orange and says min or max. The head can't be dragged while Sync is on.
- No latency. Multi-channel, and it uses much less CPU than Three Heads.

## Granular

Cuts what you just played into pieces and plays them back over and around your playing: as overlapping loops, a soft wash, a rhythm, a trail of notes, a drone or stutters. The pieces can play at half, normal, double or four times the speed, forwards or backwards, so their pitch moves by octaves. It remembers about the last 20 seconds. Its output is stereo, from a mono or stereo input.

![Granular, looping what was just played at four speeds](images/granular@2x.png)

- **Mode**, the buttons at the top, sets what happens to the pieces. The second and third knobs change with it.
  - **Loops** repeats short stretches of your latest notes, several at a time, each fading as it goes. **Loops** sets how many can play at once, and **Repeats** how many times each goes round. When all of them are busy, a new note takes over from the oldest.
  - **Texture** scatters many small grains of the last few moments over each other, for a wash behind your playing that goes on for a while after you stop. **Density** sets how many grains, and how far back they come from, and **Decay** how long the wash takes to die away.
  - **Slicer** cuts the last stretch of your playing into slices and plays them back one a step, in an order of its own, for a rhythm made from your playing. **Steps** sets how many slices, from 2 to 16, and **Repeats** how many times the rhythm goes round before newer playing can replace it. **Per Note** starts each slice at a note you played, instead of cutting evenly.
  - **Trails** answers each note with the last few you played, one after another, ringing over each other. **Notes** sets how many, and **Repeats** how many times they come round.
  - **Drone** sustains your latest note as a steady pad, with a layer for each speed. **Motion** sets how much the pad stirs, and **Decay** how long it lasts.
  - **Stutter** breaks into your playing now and then with a burst of quick repeats. **Chance** sets how often, and **Scramble** how much a burst is mixed up, with its slices rearranged, reversed, at other speeds or left out. **Mute Dry** silences your playing during a burst, so the burst replaces it.
- **Time** sets the length of a piece or a step, from 30 ms to 4 seconds. With **Sync**, it's a note value at the preset's tempo. With a long Time, fewer repeats, steps, or notes fit in what it remembers, and the knobs show how many there are.
- **Speeds** sets how fast the pieces play: **1/2x** is an octave down, **2x** an octave up and **4x** two octaves up. Choose as many as you like, and the pieces share them out.
- **Reverse** plays the pieces backwards.
- **Envelope** sets how each piece starts and ends: **Swell** fades it in slowly, **Even**, in the center, keeps it level, and **Pluck** starts it at once and lets it die away.
- **Slide**, in Loops, glides the pitch of each loop from one of the chosen speeds to another as it plays, or down an octave if there's only one.
- **Order**, in Slicer, chooses one of 99 orders for the slices, each with its own speeds and rests. The same number always gives the same order, and it's saved with your setup. **Shuffle** picks another at random.
- **Crush**, **Filter**, **Resonance**, vibrato (**Rate** and **Depth**) and **Reverb** shape the pieces and leave your dry playing alone. Crush makes them grittier. The reverb can be a **Room**, a **Hall** or a **Cloud**, which swells in and lasts longest.
- **Level** sets how loud the pieces are, and **Mix** the dry sound against them, from dry to only the pieces.
- **Hold**, a footswitch of its own beside the effect's, keeps the effect going on one note, so you can play over it dry: hold a low note in Drone and solo on top, for example. Step on it while a note rings to hold that note. Or step on it first: its light blinks while it waits for you to play, and stays on once it has the note. Quick notes are held together, as a phrase. You can still change Mode and every other control while a note is held. Step on Hold again to let go. Turning the effect off also turns Hold off, and it isn't saved with your setup.
- The window's picture shows what your settings do to two example notes, played at the gray vertical lines. Each bar is a piece: from left to right is time, higher is faster, and brighter is louder. In Slicer it shows the order you've chosen. Texture and Stutter leave much to chance, so there it's only an example, and what you hear is different every time.
- Switched back on, Granular starts with nothing recorded.
- No latency. It uses little CPU.

## Reverb

A smooth stereo reverb for everyday use, from a small room to a large hall, tuned for synths and other sustained sounds. Its output is stereo, from a mono or stereo input, so a mono synth gets a stereo reverb.

- **Mix** sets how much reverb you hear, from dry to all reverb. When the Reverb is on a branch of its own, mixed back in beside the dry sound, set it to 100%.
- **Pre-delay** leaves a gap of up to 250 ms before the reverb starts, which keeps the attack of each note clear.
- **Size** sets how big the space is, and **Decay** how long the reverb takes to die away, from 0.2 to 30 seconds (the time to fall by 60 dB). The reverb stays about as loud at any Size; a longer Decay makes it only a little louder.
- **Modulation** adds slow movement to the tail, which smooths out metallic ringing. Turn it down if held notes waver in pitch.
- **Low Cut** and **High Cut** filter what goes into the reverb.
- **Low Decay** and **High Decay** set how long the lows, below about 200 Hz, and the highs, above about 4 kHz, ring, as a share of Decay. A lower Low Decay keeps bass and pads from turning to mud, and a lower High Decay gives a darker, softer tail.
- **Width** narrows the reverb from full stereo to mono.
- **Duck** turns the reverb down while you play, by up to 24 dB, and lets it come back up as you stop, so a long tail doesn't bury your playing. It goes by how loud you've been playing, so there's no threshold to set. What Freeze holds ducks too. At 0, the default, it's off.
- **Freeze**, a footswitch of its own beside the effect's, holds the reverb as it is, for as long as it's on, and lets nothing new in, for a drone or pad under what you play; its light is on while Freeze is. With nothing in the reverb yet, Freeze waits for you to play, then holds what has built up. A held sound stays when you switch **Character**. Freeze isn't saved with your setup.
- The window shows what you play, in gray, then the reverb: left above the line, right below, and darker as it loses treble.
- **Character** sets what kind of reverb it is. Switching Character crossfades over 20 ms.
  - **Modern**, the default, is the reverb above: smooth and full-range.
  - **Vintage** makes it a late-1980s 16-bit rack reverb, the kind on many records of the late '80s and '90s: far less diffusion, so the echoes stay apart for longer before they merge, for a sparser, grainier tail; converters whose band stops at 15 kHz; and a tank stored in 16 bits, whose tail turns grainy at the very end and then stops dead.
  - **Lo-Fi** goes further, to a budget reverb of the early 1980s: Vintage's tail, through 10-bit converters behind a compander that sample at 20 kHz with gentle filters, so the band stops at about 7 kHz, some of what's above it aliases back down, and a gritty noise rides on the reverb and follows its level. For the darker sound of those units, also lower High Decay; Modulation is up to you, as many of them didn't have it. Vintage and Lo-Fi use a little more CPU. Freeze holds their tails as it does Modern's.
  - **Plate** (in the style of the EMT 140) is a studio steel plate of the late 1950s, modeled from the way the plate itself vibrates: dense from the start, with no separate echoes, the highs reaching the pickups a moment before the lows, and a tail that turns darker as it rings, as the plate's own highs die away sooner (at a Decay of 5 seconds with High Decay at 100%, about 1.5 seconds at 10 kHz, as on the real ones). Like those plates it has one driver, fed the sum of both sides, and its two pickups give the stereo. A plate is one size and doesn't move, so Size and Modulation are hidden. **Decay** does what the plate's damper did, which on the real ones went from about 1 to 5 seconds. Switching to or from Plate, the reverb you leave takes nothing new in and rings out. Plate uses more CPU than the others, about 3% of one core at 48 kHz.
  - **Spring** is the spring reverb of a guitar amp, modeled from the way two long coiled springs vibrate. The highs travel along a spring more slowly than the lows, so a sharp note comes back as a quick rising chirp, the drip, and then again and again as it runs back and forth. It stops at about 4 kHz, as springs do. **Dwell** sets how hard the springs are driven: at 0 they're clean, and higher is thicker, with more drip. Like a plate, a tank of springs is one size and doesn't move, so Size and Modulation are hidden, and both sides are summed into it. Switching to or from Spring, the reverb you leave rings out. It uses no more CPU than Modern.
  - **Cloud** is a vast ambient wash, for pads and slow swells: the sound arrives sparse and swells in over about a third of a second, and three times the modulation keeps the tail moving and chorused. It's made for long Decay times, from about 10 seconds up to the 30-second maximum, and with Shimmer and Bloom it gives the endless washes of ambient music. Its tail is as long as Decay says, Freeze holds it, and it uses no more CPU than Modern.
- **Shimmer** shifts the pitch of the reverb, for the bright, rising pads of ambient guitar and synth.
  - **Off**, the default, leaves the reverb as it is.
  - **Input** shifts what goes into the reverb, mixed with the unshifted sound by **Amount**: below about 60% the shifted sound is the quieter of the two, above it the louder, and at 100% it's nearly all of it.
  - **Regen** shifts the reverb's own sound and feeds it back in, so each pass climbs another interval: an octave up, then two, then three, each quieter than the last, and as the tail fades the highest parts are the last to go. Amount sets how much goes round. A longer Decay gives more shimmer; past about 8 seconds it's held back, so the tail always dies away.
  - **Both** does the two together.
  - **Interval** sets how far it shifts: Octave Down, Fourth Down, Fourth Up, Fifth Up, Octave Up (the default), Octave and Fifth or Two Octaves. **Interval 2** adds a second interval beside the first, each at half the level: Octave Up with Fifth Up is a classic. Freeze holds the shimmer as it is, without climbing further.
- **Bloom** makes the reverb swell in rather than arrive at once: its **Time** sets how long the reverb takes to reach its peak, from 0.2 to 0.8 seconds. Turned right down, it's Off. **Feedback** feeds the bloom back on itself, for a longer tail with thinner lows: at 50% the tail is a little longer, and at 100% it rings for about 45 seconds, whatever Decay is. Shimmer and Bloom work with every Character, Plate too, and together: Bloom into Shimmer gives a slow, rising wash. Each uses a little more CPU while it's on.
- Turned off and on again, the Reverb starts with no tail.
- No latency. It uses very little CPU, and almost none while there's no sound.

The product and company names on this page are trademarks of their owners, who aren't affiliated with Curve and don't endorse it. See [Product names](curve-plugins.md#product-names).
