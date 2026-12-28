# Modulation and Filters

## BBD Modulation

A flanger, a stereo chorus, an analog delay, a vibrato and a bass chorus, each modeled on the circuit of a classic 1980s BBD (bucket-brigade delay) pedal. Choose one with the buttons at the top.

![BBD Modulation, with its Chorus model](images/bbd-modulation@2x.png)

- **Flanger** (Boss BF-2) has the pedal's four controls.
  - **Manual** sets the delay, from 6.4 ms down to 0.5 ms.
  - **Depth** sets how far the LFO sweeps it; at 100%, Manual has no effect, as on the pedal.
  - **Rate** sets the LFO's speed, from one sweep every 14 seconds to 12 a second, and the sweep narrows at fast rates.
  - **Res** (resonance) adds feedback for a ringing, metallic sound. Near the top of its range it can oscillate by itself at short delays, so turn it down if it whistles.
- **Chorus** (Boss CE-3) is a stereo chorus.
  - **Rate** sets the LFO's speed, from one sweep every 3 seconds to almost 4 a second, and **Depth** how far it sweeps the delay around 5 ms.
  - **Mode** sets what the pedal's two outputs give, on left and right: in **I**, dry plus chorus on the left and dry minus chorus on the right, for a wide stereo chorus that's still a plain chorus in mono; in **II**, only the chorus on the left, for vibrato, and the dry sound on the right. Odd channels get the left output and even channels the right.
  - **Width**, Curve's addition, sets how far apart left and right are: at 100%, the default, they're the pedal's two outputs; lower it to bring the right toward the left output, and at 0% both sides get the left output, as the pedal sounds into one amp.
- **Analog Delay** (Boss DM-2) gives warm echoes, each darker than the last.
  - **Repeat Rate** sets the delay, from 300 ms down to 20 ms, with most of the change near the top of the knob, as on the pedal.
  - **Echo** sets the level of the echoes, and **Intensity** how many repeats. From about 90%, the echoes build up and run away by themselves, so turn Intensity down if it takes off.
  - A compander keeps the delay chip's hiss down, as on the pedal: you hear it only under the echoes. At long delays the chip also adds a faint metallic hash above the echoes, which a guitar amp's speaker would normally hide. **Smooth** removes it. It isn't on the pedal, so it's off by default.
- **Vibrato** (Boss VB-2) gives only the effect, so the pitch of the whole sound wavers. **Rate** sets the speed, from 2 to 14 a second, and the swing narrows at fast rates, as on the pedal. **Depth** sets how far the pitch swings; near the top it gets very deep. **Rise Time** sets how long the vibrato takes to come up each time the effect is switched on, from at once to about 3 seconds, as on the pedal.
- **Bass Chorus** (Boss CE-2B) is modeled on the circuit of a classic 1980s BBD bass chorus pedal. It's mono: each channel gets the same chorus, on its own. **Rate** sets the speed, from one sweep every 3 seconds to about 3.5 a second, and **Depth** how far the LFO sweeps the delay around 5 ms. **E.Level** sets the chorus against the dry, from 16 dB below it up to equal. As on the pedal, the higher E.Level is, the more of the low end it keeps out of the chorus, so the bass's fundamental stays steady: the chorus thins out below about 60 Hz at the minimum and below about 300 Hz at the maximum.
  - **Low Filter**, Curve's addition, from a later bass chorus pedal (Boss CEB-3), keeps more of the lows out. At the top, the default, it's the pedal's own sound; turn it down to raise its cutoff, to about 130 Hz at the middle and 1 kHz at the bottom.
- All five have **Drive**, which sets how hard the signal drives the circuit, for more or less of its saturation, without changing the output level. Higher compresses and colors the sound more, like a hot guitar into the pedal; the chorus shows it more than the flanger.
- **Noise** sets the delay chip's hiss, from off, the default, up to 0 dB, the pedal's own level.
- No latency. Multi-channel, with one LFO or clock for every channel so the stereo image stays put.

## Phaser

Three phasers, each modeled on the circuit of a classic 1970s phaser pedal. Choose one with the buttons at the top. A phaser mixes the sound with a copy passed through a chain of all-pass stages, which cuts notches in the spectrum, and an LFO sweeps them up and down.

- **JFET** (MXR Phase 90) has four stages, swept by transistors, for a smooth, vocal sweep with two notches. **Speed** sets the LFO, from one sweep every 7 seconds to 8 a second, and the sweep narrows at fast speeds, as on the pedal. **Feedback** feeds the last stage back into the second, as the pedal's later version does, for a stronger, more pronounced sweep.
- **Optical** (MXR Phase 100) has ten stages, six of them swept by light-dependent resistors, for five notches and a rich, liquid sound. The sweep rises quickly and falls back slowly, as the resistors recover from the light. **Speed** sets the LFO, from one sweep every 10 seconds to 10 a second. **Intensity** works as the pedal's switch: **1** a narrow sweep, **2** a wide one, **3** and **4** the same with feedback.
- **OTA** (Electro-Harmonix Small Stone) has four stages, built around transconductance amplifiers, which add a little grit on loud signals. **Rate** sets the LFO, from one sweep every 11 seconds to 16 a second. **Color** feeds the output back to the input, for a deep, resonant sweep close to whistling. As on the pedal, it also widens the sweep and slows the LFO by about a third.
- All three have **Drive**, which sets how hard the signal drives the circuit without changing the output level. Higher brings out the transistors' and amplifiers' grit, most of all on JFET. The effect plays at about the level of the dry sound.
- No latency. Multi-channel, with one LFO for every channel so the stereo image stays put.

## Tremolo

Three tremolos, each modeled on the circuit of a classic tremolo: a 1990s pedal and two 1960s amps. Choose one with the buttons at the top. A tremolo turns the level up and down, with an LFO.

- **VCA** (Boss TR-2) is the pedal, from a smooth throb to a hard chop.
  - **Rate** sets the LFO, from about once a second to 13 times a second.
  - **Wave** sets its shape: at the bottom a triangle, for a smooth, even throb; turned up, the triangle is clipped toward a square, which holds the level up for most of each cycle and chops a short gap into the sound, as on the pedal.
  - **Depth** sets how far the level dips: at 0% there's no tremolo, at 100% the dips go almost to silence. As on the pedal, the lowest bass, below about 85 Hz, is a little lighter while the effect is on.
- **Optical** (Fender Deluxe Reverb, AB763) is a mid-1960s amp's tremolo: a neon lamp flashes once each cycle onto a light-dependent resistor, which pulls the level down. The level drops quickly as the lamp flashes and comes back more slowly as the resistor recovers, for a deep, pulsing throb. **Speed** sets the LFO, from about 4 to 12 times a second. At fast speeds the resistor can't recover fully between flashes, so the tremolo gets shallower, as on the amp. **Intensity** sets how far the level is pulled down.
- **Harmonic** (Fender Concert, 6G12-A) is an early-1960s amp's harmonic tremolo: it splits the sound into lows and highs, and raises one while it lowers the other, for a softer, swirling movement rather than a throb. **Speed** sets the LFO, from about 3 to 9 times a second; the swing narrows at fast speeds, as on the amp. **Intensity** sets how far the bands rise and fall; most of the change is in the top quarter of the knob. **Drive** sets how hard the signal drives the tube, from −24 to +18 dB, without changing the level: higher adds warmth and compression, and narrows the swing. As on the amp, the midrange where the bands cross over, around 400 Hz, is quieter than the lows and highs, even with Intensity at 0.
- VCA's and Optical's level never goes above the dry sound's. Harmonic's bands do at the tops of their swing, which makes up for its quieter midrange.
- **Sync**, Curve's addition, sets the rate from the preset's tempo: the rate becomes a note value, from a whole note to a 32nd, including dotted notes and triplets. While the transport plays, the LFO follows the beat: on each beat of the note value, VCA's and Optical's level is at its top, and Harmonic's highs are at their loudest. The amps' oscillators run free, as on the amps, so Sync sets their speed and gently pulls them onto the beat: started on the beat, they're in time at once; otherwise they settle within a few seconds. A note value faster or slower than the circuit can go is held at its fastest or slowest rate, and the readout at the top right of the picture says so; the LFO then runs freely.
- The readout at the top right of the picture shows the LFO's rate now. Switched on, or to another model, the LFO starts afresh, at the top of its cycle.
- No latency. Multi-channel, with one LFO for every channel so the stereo image stays put. Harmonic uses the most CPU of the three.

## Rotary

A rotating speaker and its tube amp, heard through two microphones. As the speaker turns, the sound swells, wavers in pitch and moves from side to side. Choose one of two cabinets with the buttons at the top.

- **Horn & Drum** is an organ's cabinet, in the style of a Leslie 122: the highs, above about 800 Hz, come from a spinning horn, and the lows from a spinning drum. The two turn at slightly different speeds, and the heavy drum takes much longer than the horn to change speed.
- **Drum** is a guitarist's cabinet, in the style of a Fender Vibratone: one speaker playing into one spinning drum, for a darker, simpler sound.
- **Speaker**, on Drum, is the cabinet's own amp and speaker. Turn it off to use a cabinet IR instead: only the spinning drum and the microphones' positions are left, and Drive goes away.
- The first footswitch switches between **Slow** and **Fast**, and the rotors take their time to get there. **Brake** lets them run down to a stop. Map either to a pedal with [MIDI Learn](midi-control.md).
- The **Slow** and **Fast** knobs trim the two speeds; 100% is the cabinet's own, about 40 and 400 turns a minute. **Acceleration** sets how quickly the rotors change speed: at 200%, twice as quickly.
- **Drive** sets how hard the amp is driven, from clean to a growl.
- **Balance**, on Horn & Drum, favors the drum to the left and the horn to the right.
- **Distance** sets how far the microphones are from the cabinet: close is choppier, far is smoother. **Width** sets how far apart they are around it, for a wider stereo sound; at 0% both are in the same place, and the sound is mono.
- The picture shows the cabinet from above with the microphones, and how fast the rotors are turning now.
- No latency. Mono or stereo in, stereo out. The cabinet has one amp, so a stereo sound is mixed to mono on its way in.
- **Where to put it**: Rotary is a whole cabinet, so it needs no cabinet IR.
  - For an organ, synth or voice, put it after the instrument, with delay and reverb after it.
  - For a guitar, put Drum after the [Guitar Amp](amps-and-cabinets.md) or an amp model. For a particular speaker's sound, or if a distorted amp sounds fizzy, turn Speaker off and add an **IR Loader** with a cabinet IR, before or after Rotary. After it, a stereo IR stays stereo.

## Envelope Filter

Three auto-wahs and a wah pedal. Choose one with the buttons at the top. An auto-wah sweeps a resonant filter with your playing: each note opens it, and it closes as the note fades.

- **Optical** (DOD 440) is modeled on the circuit of a classic 1970s to 1990s envelope filter pedal. Your playing, amplified, lights an LED, and a light-dependent resistor tunes a resonant peak over the dry sound, for a smooth, vocal sweep.
  - **Input** sets how hot your signal is into the circuit: through an interface a guitar is often far quieter than a pickup into a pedal, so turn it up if Level has to be near the top; the output level stays the same.
  - **Level** sets how hard you need to play to move the filter: the sweep starts once you play past a threshold and opens fully about 7 dB above it, so set it so that soft notes barely move it and hard ones open it fully.
  - **Range** sets where the sweep starts, from about 40 Hz to 450 Hz; the top is about 4 kHz. The peak rises quickly and falls back slowly, as the resistor recovers from the light.
- **Synth** (Mutronics Mutator) is styled on a classic 1990s studio envelope filter: a 24 dB/oct low-pass, as on a synth.
  - **Sensitivity** sets how hard your playing drives the envelope.
  - **Attack** and **Release** slow how fast the envelope may rise, up to 2 seconds, and fall, up to 5 seconds; at 0 it follows your playing.
  - **Env Sweep** sets how far the envelope moves the cutoff, up to 10 octaves up or down, and **Cut Off** where it starts.
  - **Resonance** makes the filter fatter at low settings and gives it a vocal twang higher up; near the top it oscillates by itself, at the cutoff.
  - **Gate** turns the envelope into a gate: fully open while you play louder than Sensitivity's threshold, closed below it, shaped by Attack and Release.
  - **VCA** lets the envelope set the level too, so quiet notes are quieter and the silence between notes stays silent, like a noise gate.
  - It also has an LFO: **Rate** from 0.1 to 100 times a second, a triangle, square or ramp shape, and **LFO Depth**, which starts at 0, so the LFO is off until you turn it up. **LFO to** sends it to the level (**VCA**), the filter (**VCF**) or both.
  - **Stereo Inverted** turns the LFO upside down on the right, for stereo sweeps and auto-panning.
  - Each channel has its own envelope; **Linked** gives them one, from their mix.
  - **Sidechain** makes the envelope follow the node's second pair of input pins instead, for example a drum loop sweeping a synth pad.
- **Trigger** (Lovetone Meatball) is styled on a classic 1990s triggered filter pedal. Each note louder than **Sensitivity** fires a sweep: it rises at the speed **Attack** sets, while the note holds the trigger, and falls back at the speed **Decay** sets, so the sweep has the same shape on every note, however the note fades. A slow Attack with a short Decay barely moves it, as on the pedal.
  - **Intensity** sets how far the sweep goes; **Sweep** sets which way, **Up** or **Down**.
  - **Filter** chooses a high-pass (**HP**, 12 dB per octave), band-pass (**BP**, 6 dB per octave each side) or low-pass (**LP**, 12 dB per octave), lit by an LED as in Optical, and **Range** places it, in four steps an octave apart.
  - **Color** adds resonance, up to just short of oscillation.
  - **Blend** mixes it with the dry sound: the low-pass and high-pass come out upside down against it, so in between they cancel parts of the sound, for phase-like effects with a sweet spot.
  - **Trigger** **Off** makes a fixed filter that Intensity sets; **½** ignores the bass, below 150 Hz, so high notes fire it more readily.
  - **Supply**, **9 V** or **12 V**, sets the headroom: at 9 V high Color settings clip sooner.
- **Wah** (Dunlop Cry Baby) is modeled on the circuit of a classic wah pedal, with its inductor, for the familiar vocal sweep from about 450 Hz, heel down, to 1.6 kHz, toe down.
- **Source**, below the panel, sets what moves the filter.
  - **Envelope** is your playing; with Wah, **Sensitivity**, **Attack** and **Release** set how it opens the wah.
  - **Pedal** gives you **Position**, from heel down at 0% to toe down at 100%: map an expression pedal to it with [MIDI Learn](midi-control.md), and the Optical, Synth and Trigger models become manual filters, Position taking the envelope's place.
  - **LFO** sweeps the filter with the LFO, from 0 up to its Depth.
- The readout at the top right of the picture shows the filter's frequency now, and the light beside it is lit while Trigger's trigger, or Synth's gate, is open. Switched on, or to another model, the effect starts afresh.
- No latency. Multi-channel, each channel filtered on its own. Optical and Wah use the most CPU of the four.

The product and company names on this page are trademarks of their owners, who aren't affiliated with Curve and don't endorse it. See [Product names](curve-plugins.md#product-names).
