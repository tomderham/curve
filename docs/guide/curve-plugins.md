# Curve Plugins

Curve includes these plug-ins. To add a plug-in to a preset, right-click the editor background and select Curve Plugins. They're grouped there under the same headings as below, with the tools first.

Point at a control in one of their windows to see what it does, whether or not the editor is open.

Make the window of the Meter, Tuner, Audio Recorder, Looper, Player, Metronome or Music Remote smaller, for example to fit a stage layout, and it keeps the controls you play with, and leaves out options as it gets smaller. Make it bigger to get them back.

The windows of Gain, Compressor, Clipper, Pan, Stereo Utility, Delay, Headphone Crossfeed and the effects (BBD Modulation, Envelope Filter, Phaser, Reverb, Saturation and Tremolo) can be made any size, and their controls grow or shrink to fit. Those with a footswitch, made small enough, show only the footswitch, under the plug-in's name, for example to switch it from a stage layout.

## Tools

Tools have no audio, only a window: the Transport, Score Viewer and Music Remote. They're listed first under Curve Plugins, and in the editor they're shown as chips in a strip at the top, outside the signal flow, rather than as nodes to connect. Double-click a chip, or click its window button, to open its window, and click the button again to close it. Right-click it for the same options as a node. A preset has at most one of each: choosing one it already has, which is ticked in the menu, brings its window to the front. The [menu bar panel](menu-bar-panel.md) can have a button for each, in its Tools section, which is off until you turn it on in Preferences > Menu Bar.

### Transport

The preset's tempo, time signature, Tap and Play/Stop, and Mono, Dim, Mute, the volume and the output level, in a window of their own. It's the editor's top bar, and the [menu bar panel](menu-bar-panel.md)'s Tempo and Output sections, for a stage layout where you don't want the editor open. It has no audio. In a narrow window, it puts the output controls on a second row, and in a narrow, tall one it uses four rows. Its controls grow to fill a taller window.

The tempo and time signature are the preset's, and the output controls are Curve's, so they're the same wherever you change them. Its window opens with the preset, and stays where you put it, as other plug-ins' windows do.

### Score Viewer

Shows a PDF or an image of a score, chart or lyrics. It has no audio. Click Open..., or drag a file onto its window. PDF, PNG, JPEG, TIFF, GIF and HEIC files work.

Turn pages with its buttons, a trackpad swipe, or, while Curve is the active app, the arrow keys, Page Up and Page Down, or the Space bar, which is what most Bluetooth page-turner pedals send. You can also map Next Page and Previous Page to a controller with [MIDI Learn](midi-control.md). Click Two Pages to show two pages side by side.

The file and page are saved with the preset. Set it to Vary by Scene to give each [scene](presets.md) its own page. When the preset's plug-in windows are [locked](editor.md) with their title bars hidden, it shows only the score. Open... starts in your Documents folder, or the folder chosen in Preferences, in the Files tab.

### Music Remote

Controls the Music app or Spotify, so you can play along to a song without leaving Curve. It has no audio of its own. To hear the app through your plug-ins, use [loopback](loopback.md).

Its window shows what's playing, with its artwork, and plays and pauses it, goes to the next or previous track, and moves through the song.

- **Music:** search your library in the Library tab, or play one of your playlists. Search Apple Music opens the search in the Music app, for songs that aren't in your library.
- **Spotify:** Curve can't search Spotify. In Spotify, select Share > Copy Link on a song, album or playlist, then paste the link into Music Remote and press Return.

In a smaller window, what's playing and the controls share one row, with the library still below them. Smaller still, down to about 200 points tall, the tabs and the search share a row, beside a smaller picture, with a short list of results. A wide, short window, such as a strip along the bottom of a stage layout, puts the library beside what's playing instead. Only a very short, narrow window shows what's playing alone.

The first time, macOS asks whether Curve may control Music or Spotify. Allow it, or Music Remote can't work.

## EQ

- **Parametric EQ:** a shortcut to Apple's AUNBandEQ multi-band parametric EQ, often used for calibration. Multi-channel. The same menu can [import a headphone profile or EQ file](eq-and-autoeq.md).

## Headphones

- **Headphone Crossfeed:** crossfeed for more natural stereo imaging on headphones, with an adjustable amount. The footswitch in the window turns it on and off, to compare, and does the same as the node's own bypass button. Stereo.
- **Headphone Speaker Emulation:** emulates mid-field studio speakers on headphones, including crossfeed. Stereo.

## Level

- **Gain:** volume trim from -96 dB to +24 dB, with a mute toggle. Multi-channel. 0 dB is at the middle of the knob. For more gain, add a second Gain node.
- **Compressor:** two classic compressor pedals, a levelling amplifier and a limiter. Choose one with the buttons at the top; switching crossfades from one to the other. The meter at the bottom shows how much the gain is being turned down, or, with **Output** selected beside it, the output level, as the Meter shows it: RMS, true peak, and a line at the held true peak.
  - **OTA** is modeled on a 1970s Dyna Comp-style compressor pedal, built around an OTA (operational transconductance amplifier) chip: a squashed, even sustain, with a click on each note's attack, as the gain comes down a moment after the note starts. **Sensitivity** sets how much quiet notes are brought up, from about 13 to 39 dB. **Output** sets the level. After each note, the gain takes a second or two to come back up.
  - **VCA** is modeled on a 1980s CS-3-style compressor pedal, built around a VCA (voltage-controlled amplifier) chip: smoother, with lots of sustain. **Sustain** sets how much quiet notes are brought up, from about 7 to 46 dB. **Attack** sets how quickly the gain comes back up between notes, from about a second down to a tenth of a second: higher lets more of each note's attack through, and at the top low notes get a little grit as the gain rides each cycle. **Tone** cuts or boosts the treble, by up to 10 dB. **Level** sets the output level.
  - **Optical** is modeled on an LA-3A-style solid-state levelling amplifier, whose gain is set by an optical cell, a light panel shining on a photoresistor: gentle and smooth, for vocals, bass and mixes. **Peak Reduction** sets how much it compresses, and **Gain** the level afterward. With **Limit** off, the ratio is about 2.5:1; on, about 4:1 in deep compression. It responds in about a millisecond, recovers halfway in about 60 ms, and then slowly, over a few seconds, or up to 15 after long, heavy compression, as the cell does.
  - **Limiter** is a clean lookahead limiter: its output doesn't go over **Ceiling**, from -12 to 0 dBTP, measured as true peak, as the Meter measures it. **Input** sets the gain into it, from -12 to +24 dB: higher limits more and sounds louder. **Release** sets how fast the gain recovers after brief peaks, from 10 ms to 1 second. After long limiting it recovers up to 5 times more slowly, so sustained material doesn't pump.
  - OTA and VCA have **Drive**, from -24 to +12 dB, which sets how hard the signal drives the pedal. They keep the output level about the same, but more Drive compresses sooner and adds more of the circuit's grit.
  - **Link**, on by default, gives every channel one detector, so they're all turned down together and the stereo image holds. Turn it off to compress each channel on its own. **Reset** sets the model's controls back to their defaults; double-click a knob to reset just that one. With **Output**, **Level** or **Gain** at 50%, the output stays below -1 dBFS whatever else you set, even on the hardest attacks. The defaults take about 10 dB off playing that peaks around -12 dBFS; for softer playing, around -24 dBFS, turn Sensitivity, Sustain or Peak Reduction up to about 75%. On Optical, more Peak Reduction also lowers the level, as on the original: bring it back with Gain, which rounds off rather than going over full scale. The Limiter's defaults leave such playing alone and catch only peaks. The footswitch in the window does the same as the node's own bypass button, and its light is on while the effect is.
  - 2 ms of latency (96 samples at 48 kHz), the same for every model, because the Limiter looks ahead. Curve compensates for it, and Bypass keeps the same delay, so switching models or bypassing doesn't shift the timing. Multi-channel.
- **Clipper:** hard clips each channel at a ceiling from -50 to 0 dBFS, as a safety guard against EQ boosts, with a clip indicator. It only adds protection when the ceiling is below 0 dBFS. The footswitch in the window does the same as the node's own bypass button. No latency. Multi-channel.
- **Meter:** shows one of four views of whatever you connect to it. Levels shows RMS, averaged over about 300 ms (a sine reads 3 dB below its peak), true peak in dBTP, and stereo correlation, where +1 is mono and -1 is out of phase. VU shows needle meters with a 300 ms rise, and you can choose the level that reads 0 VU: -20, -18, -14 or -10 dBFS. Loudness shows momentary, short-term and integrated LUFS (ITU-R BS.1770 / EBU R128), with the last minute of history. Spectrum shows both channels' combined power, and L/R overlays them separately. Clip lights when a sample goes over 0 dBFS, and stays lit until clicked. It measures while its window is open, or while the [menu bar panel](menu-bar-panel.md) shows it, and integrated loudness restarts each time the window opens. It has no outputs by default, so connect it as a branch from any pin. To put it inline, add outputs with Configure Audio I/O, and audio then passes through unchanged. No latency. Mono or stereo.

## Stereo

- **Pan:** places a mono input in the stereo output, with a pan law of 0, -3, -4.5 or -6 dB at center. With a stereo input, set using Configure Audio I/O, it acts as a balance control.
- **Stereo Utility:** swap left and right, mono sum, left or right only, and stereo width from 0 to 200%. Stereo.
- **Mid/Side Encoder:** converts left and right to Mid on the first pin and Side on the second. Stereo.
- **Mid/Side Decoder:** converts Mid and Side back to left and right. Put an encoder and decoder around separate processing of the two pins. The round trip is bit-exact. Stereo.

## Time and Phase

- **Delay:** whole-sample delay of up to 2 seconds, shown in samples, milliseconds or centimeters, for speaker alignment or syncing audio with video. Changing it during playback may cause a brief click. Multi-channel.
- **Invert Phase:** inverts the polarity of each channel. Multi-channel.

## Tuning

- **Tuner:** a tuner for guitar, bass and other instruments, from a pickup or a microphone. It names the note it hears, from A0 to C8, and shows how far off it is in cents, hundredths of a semitone. The reading turns green within 1 cent. It reads the string's fundamental, as other tuners do, and keeps the last note for 3 seconds after it stops. It measures while its window is open, or while the [menu bar panel](menu-bar-panel.md) shows it, and uses no CPU otherwise.
  - The needle finds the note and shows roughly how far off it is. A mark briefly shows where the pluck started, since a string goes sharp as it's plucked and then settles. The ring around the needle is a strobe, for the last cent: it stands still when the string is in tune, and turns left when it's flat and right when it's sharp, faster the further off it is.
  - The menu at the top left sets what to tune. **Chromatic**, the default, reads the nearest note. Pick an instrument and the Tuner reads the nearest of its strings instead, and shows them along the bottom. Instruments include guitar tunings, 7-string guitar, 4-, 5- and 6-string bass, ukulele, violin, viola, cello and mandolin. **Custom Strings...** takes your own tuning, for example `D2 A2 D3 G3 A3 D4`, with a cents offset if you like, such as `G3-2`. Click a string to measure against it alone, for a string that's too far off to be read as the right one. Click it again to go back.
  - Each string is marked green or orange as you tune it. A mark goes after 2 minutes without that string being played, since it may have drifted by then. **Clear String Marks** in the **...** menu clears them all at once, to start again.
  - The menu beside it sets the reference, the pitch of A4, from 415 to 466 Hz. **Learn from a Note** sets it from a note you play, for tuning to a piano or another instrument. Play any note and let it ring.
  - **Check Intonation** in the **...** menu checks a guitar string's intonation. Pick an open string, then fret the same string at the 12th fret. It shows how far the fretted note is from an octave above the open string, and which way to move the saddle. After moving it, fret the string again to measure again, or pick another open string to check that one. **Start Over** clears the check, and **Done** goes back to the tuner.
  - The **...** menu also has the other settings. **Temperament** offers Equal, the default, and historical temperaments such as Just, Quarter-Comma Meantone, Werckmeister III, Vallotti and Pythagorean. **Temperament's Key** sets the key they're centered on. **Capo or Tune Down** moves the strings by up to 12 semitones, for a capo or for tuning down. **Listen To** picks which input channel to read, when the Tuner has more than one. **Show Window When Muted** opens the window when the footswitch mutes, and closes it again when you unmute.
  - The footswitch mutes the output while you tune, as a pedal tuner's does. Map it to a MIDI footswitch to tune between songs. Click **Tone** to hear the note you're tuning to, or the string you've picked, and tune by ear. It plays at about the level you've been playing, never above -21 dBFS, and stops when the window closes.
  - Make the window small and it shows just the note and a bar, for a stage layout. The panel shows the note and a dot for how far off it is. Click the arrow beside it for a needle and the strings. Its switch is the footswitch.
  - No latency: the audio passes through unchanged unless muted. Mono in and out by default. Add channels with Configure Audio I/O to read a stereo input, or remove the output to use it as a branch, like the Meter.

## Effects

- **BBD Modulation:** a flanger, a stereo chorus, an analog delay and a vibrato, each modeled on the circuit of a classic 1980s BBD (bucket-brigade delay) pedal. Choose one with the buttons at the top.
  - **Flanger** has the pedal's four controls. **Manual** sets the delay, from 6.4 ms down to 0.5 ms. **Depth** sets how far the LFO sweeps it; at 100%, Manual has no effect, as on the pedal. **Rate** sets the LFO's speed, from one sweep every 14 seconds to 12 a second, and the sweep narrows at fast rates. **Res** (resonance) adds feedback for a ringing, metallic sound. Near the top of its range it can oscillate by itself at short delays, so turn it down if it whistles.
  - **Chorus** has **Rate**, from one sweep every 3 seconds to almost 4 a second, and **Depth**, how far the LFO sweeps the delay around 5 ms. **Mode** sets what the pedal's two outputs give, on left and right: in **I**, dry plus chorus on the left and dry minus chorus on the right, for a wide stereo chorus that's still a plain chorus in mono; in **II**, only the chorus on the left, for vibrato, and the dry sound on the right. Odd channels get the left output and even channels the right. **Width**, Curve's addition, sets how far apart left and right are: at 100%, the default, they're the pedal's two outputs; lower it to bring the right toward the left output, and at 0% both sides get the left output, as the pedal sounds into one amp.
  - **Analog Delay** has **Repeat Rate**, the delay from 300 ms down to 20 ms, with most of the change near the top of the knob, as on the pedal; **Echo**, the level of the echoes; and **Intensity**, how many repeats. Each repeat is darker than the last. From about 90%, the echoes build up and run away by themselves, so turn Intensity down if it takes off. As on the pedal, a compander keeps the delay chip's hiss down: you hear it only under the echoes. At long delays the chip also adds a faint metallic hash above the echoes, which a guitar amp's speaker would normally hide. **Smooth** removes it. It isn't on the pedal, so it's off by default.
  - **Vibrato** gives only the effect, so the pitch of the whole sound wavers. **Rate** sets the speed, from 2 to 14 a second, and the swing narrows at fast rates, as on the pedal. **Depth** sets how far the pitch swings; near the top it gets very deep. **Rise Time** sets how long the vibrato takes to come up each time the effect is switched on, from at once to about 3 seconds, as on the pedal.
  - All four have **Drive**, which sets how hard the signal drives the circuit, for more or less of its saturation, without changing the output level. Higher compresses and colors the sound more, like a hot guitar into the pedal; the chorus shows it more than the flanger. **Noise** sets the delay chip's hiss, from off, the default, up to 0 dB, the pedal's own level. The footswitch in the window does the same as the node's own bypass button, and its light is on while the effect is.
  - No latency. Multi-channel, with one LFO or clock for every channel so the stereo image stays put.
- **Envelope Filter:** three auto-wahs and a wah pedal. Choose one with the buttons at the top. An auto-wah sweeps a resonant filter with your playing: each note opens it, and it closes as the note fades.
  - **Optical** is modeled on the circuit of a classic 1970s to 1990s envelope filter pedal. Your playing, amplified, lights an LED, and a light-dependent resistor tunes a resonant peak over the dry sound, for a smooth, vocal sweep. **Input** sets how hot your signal is into the circuit: through an interface a guitar is often far quieter than a pickup into a pedal, so turn it up if Level has to be near the top; the output level stays the same. **Level** sets how hard you need to play to move the filter: the sweep starts once you play past a threshold and opens fully about 7 dB above it, so set it so that soft notes barely move it and hard ones open it fully. **Range** sets where the sweep starts, from about 40 Hz to 450 Hz; the top is about 4 kHz. The peak rises quickly and falls back slowly, as the resistor recovers from the light.
  - **Synth** is styled on a classic 1990s studio envelope filter: a 24 dB/oct low-pass, as on a synth. **Sensitivity** sets how hard your playing drives the envelope. **Attack** and **Release** slow how fast the envelope may rise, up to 2 seconds, and fall, up to 5 seconds; at 0 it follows your playing. **Env Sweep** sets how far the envelope moves the cutoff, up to 10 octaves up or down, and **Cut Off** where it starts. **Resonance** makes the filter fatter at low settings and gives it a vocal twang higher up; near the top it oscillates by itself, at the cutoff. **Gate** turns the envelope into a gate: fully open while you play louder than Sensitivity's threshold, closed below it, shaped by Attack and Release. **VCA** lets the envelope set the level too, so quiet notes are quieter and the silence between notes stays silent, like a noise gate.
  - Synth also has an LFO: **Rate** from 0.1 to 100 times a second, a triangle, square or ramp shape, and **LFO Depth**, which starts at 0, so the LFO is off until you turn it up. **LFO to** sends it to the level (**VCA**), the filter (**VCF**) or both. **Stereo Inverted** turns the LFO upside down on the right, for stereo sweeps and auto-panning. Each channel has its own envelope; **Linked** gives them one, from their mix. **Key Input** makes the envelope follow the node's second pair of input pins instead, for example a drum loop sweeping a synth pad.
  - **Trigger** is styled on a classic 1990s triggered filter pedal. Each note louder than **Sensitivity** fires a sweep: it rises at the speed **Attack** sets, while the note holds the trigger, and falls back at the speed **Decay** sets, so the sweep has the same shape on every note, however the note fades. A slow Attack with a short Decay barely moves it, as on the pedal. **Intensity** sets how far the sweep goes; **Sweep** sets which way, **Up** or **Down**. **Filter** chooses a high-pass (**HP**), band-pass (**BP**) or low-pass (**LP**), lit by an LED as in Optical, and **Range** places it, in four steps an octave apart. **Color** adds resonance, up to just short of oscillation. **Blend** mixes it with the dry sound: the low-pass and high-pass come out upside down against it, so in between they cancel parts of the sound, for phase-like effects with a sweet spot. **Trigger** **Off** makes a fixed filter that Intensity sets; **½** ignores the bass, below 150 Hz, so high notes fire it more readily. **Supply**, **9 V** or **12 V**, sets the headroom: at 9 V high Color settings clip sooner.
  - **Wah** is modeled on the circuit of a classic wah pedal, with its inductor, for the familiar vocal sweep from about 450 Hz, heel down, to 1.6 kHz, toe down.
  - **Source**, at the top, sets what moves the filter. **Envelope** is your playing; with Wah, **Sensitivity**, **Attack** and **Release** set how it opens the wah. **Pedal** gives you **Position**, from heel down at 0% to toe down at 100%: map an expression pedal to it with [MIDI Learn](midi-control.md), and the Optical, Synth and Trigger models become manual filters, Position taking the envelope's place. **LFO** sweeps the filter with the LFO, from 0 up to its Depth.
  - The readout at the top right shows the filter's frequency now, and the light beside it is lit while Trigger's trigger, or Synth's gate, is open. The footswitch in the window does the same as the node's own bypass button, and its light is on while the effect is. Switched on, or to another model, the effect starts afresh.
  - No latency. Multi-channel, each channel filtered on its own. Optical and Wah use the most CPU of the four.
- **Phaser:** three phasers, each modeled on the circuit of a classic 1970s phaser pedal. Choose one with the buttons at the top. A phaser mixes the sound with a copy passed through a chain of all-pass stages, which cuts notches in the spectrum, and an LFO sweeps them up and down.
  - **JFET** has four stages, swept by transistors, for a smooth, vocal sweep with two notches. **Speed** sets the LFO, from one sweep every 7 seconds to 8 a second, and the sweep narrows at fast speeds, as on the pedal. **Feedback** feeds the last stage back into the second, as the pedal's later version does, for a stronger, more pronounced sweep.
  - **Optical** has ten stages, six of them swept by light-dependent resistors, for five notches and a rich, liquid sound. The sweep rises quickly and falls back slowly, as the resistors recover from the light. **Speed** sets the LFO, from one sweep every 10 seconds to 10 a second. **Intensity** works as the pedal's switch: **1** a narrow sweep, **2** a wide one, **3** and **4** the same with feedback.
  - **OTA** has four stages, built around transconductance amplifiers, which add a little grit on loud signals. **Rate** sets the LFO, from one sweep every 11 seconds to 16 a second. **Color** feeds the output back to the input, for a deep, resonant sweep close to whistling. As on the pedal, it also widens the sweep and slows the LFO by about a third.
  - All three have **Drive**, which sets how hard the signal drives the circuit without changing the output level. Higher brings out the transistors' and amplifiers' grit, most of all on JFET. The footswitch in the window does the same as the node's own bypass button, and its light is on while the effect is. As on the pedals, the effect is louder than the dry sound, by up to 6 dB at the peaks between notches.
  - No latency. Multi-channel, with one LFO for every channel so the stereo image stays put.
- **Reverb:** a smooth stereo reverb for everyday use, from a small room to a large hall, tuned for synths and other sustained sounds. Its output is stereo, from a mono or stereo input, so a mono synth gets a stereo reverb.
  - **Mix** sets how much reverb you hear, from dry to all reverb. When the Reverb is on a branch of its own, mixed back in beside the dry sound, set it to 100%.
  - **Pre-delay** leaves a gap of up to 250 ms before the reverb starts, which keeps the attack of each note clear. **Size** sets how big the space is, and **Decay** how long the reverb takes to die away, from 0.2 to 30 seconds (the time to fall by 60 dB).
  - **Modulation** adds slow movement to the tail, which smooths out metallic ringing. Turn it down if held notes waver in pitch.
  - **Low Cut** and **High Cut** filter what goes into the reverb. **Low Decay** and **High Decay** set how long the lows, below about 200 Hz, and the highs, above about 4 kHz, ring, as a share of Decay. A lower Low Decay keeps bass and pads from turning to mud, and a lower High Decay gives a darker, softer tail. **Width** narrows the reverb from full stereo to mono.
  - **Freeze** holds the reverb as it is, for as long as it's on, and lets nothing new in, for a drone or pad under what you play. The footswitch in the window does the same as the node's own bypass button, and its light is on while the effect is. Switched back on, the Reverb starts with no tail.
  - No latency. It uses very little CPU, and almost none while there's no sound.
- **Saturation:** tape, transformer and tube saturation. Choose one with the buttons at the top. The tape follows Jatin Chowdhury's analog tape model, and the tube Chris Johnson's Airwindows Tube2.
  - **Tape** models the magnetic hysteresis of tape, which rounds off and compresses peaks with mostly odd harmonics, then the playback head. **Saturation** lowers the level where the tape saturates, so it compresses sooner. **Bias** sets the tape's bias: higher is cleaner; lower widens the hysteresis for a grittier sound, and below about 25% quiet sounds drop away, as on under-biased tape. **Speed** sets the tape speed, 7.5, 15 or 30 inches per second: slower loses more treble and moves the head bump, a gentle bass lift of about 3 dB, lower (38, 76 or 152 Hz).
  - **Transformer** models a transformer's core, which saturates on the lows first, and more the lower they go, adding odd harmonics that thicken the bass while the mids and highs stay clean. **Core Size** sets how soon the core saturates: a small one saturates sooner and higher up, and thins the deep bass a little, as small transformers do; a large one stays clean until driven hard.
  - **Tube** is a tube preamp stage, with even harmonics for a warm, thick sound. **Character** sets how soon and how softly it saturates: higher saturates sooner and adds more even harmonics. Driven hard, it rounds off smoothly rather than clipping.
  - All three have **Drive**, from −24 to +24 dB, which sets how hard the signal drives the model. The level is matched: a signal at −12 dBFS comes out at the same level at any Drive, so louder parts are compressed and quieter ones come up. The footswitch in the window does the same as the node's own bypass button, and its light is on while the effect is.
  - 4 samples of latency, the same for every model: they run at 8 times the sample rate, so that the distortion doesn't fold back as inharmonic tones. Curve compensates for it, and Bypass keeps the same delay so the timing doesn't shift. Multi-channel, each channel saturated on its own. Tape uses the most CPU of the three.
- **Tremolo:** three tremolos, each modeled on the circuit of a classic tremolo: a 1990s pedal and two 1960s amps. Choose one with the buttons at the top. A tremolo turns the level up and down, with an LFO.
  - **VCA** is the pedal, from a smooth throb to a hard chop. **Rate** sets the LFO, from about once a second to 13 times a second. **Wave** sets its shape: at the bottom a triangle, for a smooth, even throb; turned up, the triangle is clipped toward a square, which holds the level up for most of each cycle and chops a short gap into the sound, as on the pedal. **Depth** sets how far the level dips: at 0% there's no tremolo, at 100% the dips go almost to silence. As on the pedal, the lowest bass, below about 85 Hz, is a little lighter while the effect is on.
  - **Optical** is a mid-1960s amp's tremolo: a neon lamp flashes once each cycle onto a light-dependent resistor, which pulls the level down. The level drops quickly as the lamp flashes and comes back more slowly as the resistor recovers, for a deep, pulsing throb. **Speed** sets the LFO, from about 4 to 12 times a second. At fast speeds the resistor can't recover fully between flashes, so the tremolo gets shallower, as on the amp. **Intensity** sets how far the level is pulled down.
  - **Harmonic** is an early-1960s amp's harmonic tremolo: it splits the sound into lows and highs, and raises one while it lowers the other, for a softer, swirling movement rather than a throb. **Speed** sets the LFO, from about 3 to 9 times a second; the swing narrows at fast speeds, as on the amp. **Intensity** sets how far the bands rise and fall; most of the change is in the top quarter of the knob. **Drive** sets how hard the signal drives the tube, from −24 to +6 dB, without changing the level: higher adds warmth and compression, and narrows the swing. As on the amp, the midrange where the bands cross over, around 400 Hz, is quieter than the lows and highs, even with Intensity at 0.
  - In all three, the level never goes above the dry sound's, except Harmonic's bands at the tops of their swing.
  - **Sync**, Curve's addition, sets the rate from the preset's tempo: the rate becomes a note value, from a whole note to a 32nd, including dotted notes and triplets. While the transport plays, the LFO follows the beat: on each beat of the note value, VCA's and Optical's level is at its top, and Harmonic's highs are at their loudest. The amps' oscillators run free, as on the amps, so Sync sets their speed and gently pulls them onto the beat: started on the beat, they're in time at once; otherwise they settle within a few seconds. A note value faster or slower than the circuit can go is held at its fastest or slowest rate, and the readout under the knobs says so; the LFO then runs freely.
  - The readout under the knobs shows the LFO's rate now. The footswitch in the window does the same as the node's own bypass button, and its light is on while the effect is. Switched on, or to another model, the LFO starts afresh, at the top of its cycle.
  - No latency. Multi-channel, with one LFO for every channel so the stereo image stays put. Harmonic uses the most CPU of the three.

## Record and Play

### Audio Recorder

Records whatever you connect to it. Multi-channel. Click the record button to start and stop. The window shows the time and a scrolling waveform while it records.

- **Name:** what recordings are called. With a name, such as Verse, they're numbered Verse 1, Verse 2 and so on. Without one, they're named Curve Recording and the date and time.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit or AIFF 24-bit. FLAC is lossless and about half the size of WAV. The 16 and 24-bit formats are dithered, so the quietest sounds fade into a faint, steady hiss instead of turning grainy, and silence stays completely silent.
- **Normalize:** saves each recording with its loudest peak at −1 dBFS, turning it up or down. Curve records to a hidden file first, then saves the recording in the chosen format once it stops, while the window says Normalizing. A silent recording isn't turned up. If a recording can't be normalized, for example because the disk is full, it's kept as it was recorded, as a WAV 32-bit Float file with (not normalized) in its name, and the window says Not normalized. The same happens to a recording Curve was recording or normalizing when it quit unexpectedly, the next time it opens.
- **Pre-roll:** Off, or the 10, 30 or 60 seconds before Record. Curve then keeps the last minute of what it hears, so if you play something you like before pressing Record, the recording still includes it.
- **Start on sound, stop after:** records by itself, starting when sound begins, including any pre-roll, and stopping after the chosen length of silence, from 2 to 60 seconds.

The last recording is shown at the bottom. Double-click it to open it, drag it into another app, or right-click it to open it, show it in Finder, rename it or move it to the Trash. Click Show in Finder to see it in the recordings folder.

Recordings are saved to your Desktop, or to the folder chosen in Preferences, in the Files tab. If a recording can't be written, for example because the disk is full, it stops and says Recording failed, with the reason when you point at it. If one can't start, for example because its folder has gone, it says so, and Start on sound waits until you turn it off and on again.

### Looper

Loops what comes in, like a looper pedal. Stereo. Map its buttons to footswitches with [MIDI Learn](midi-control.md) to play it hands-free.

- **The main button** records, closes the loop and plays it, overdubs onto it, and plays it again, in turn. It shows what it does next.
- **Stop** stops the loop. Mapped to a controller, it also plays a stopped loop again. **Undo** undoes the last overdub, and Redo puts it back. **Clear** clears the loop.
- **Start:** whether the first recording starts at once (Immediately), after a one-bar count-in at the preset's tempo and time signature (After a 1-Bar Count-in), or when sound comes in (When Sound Starts).
- **Sync to Tempo:** rounds the first loop to a whole number of bars at the preset's [tempo and time signature](editor.md).
- **Loop Volume:** how loud the loop plays.
- **Older Layers:** how much of what's already there each overdub keeps, from 100% down. Lower values let older layers fade away.
- **Reverse** and **Half Speed:** play the loop backwards, or at half speed, an octave down.
- **Fade Out on Stop:** Stop fades the loop out over 3 seconds. Press Stop again to stop at once.
- **Save as File...:** saves the loop as a 24-bit WAV file. Loops aren't saved with presets.

In a smaller window, the Looper keeps the controls you play with, and shows as many of its options as fit, starting with Loop Volume and Start.

A loop can be up to 60 seconds long.

### Player

Plays audio files from a playlist, such as backing tracks. It has outputs only, like an instrument, so connect it to the Audio Output node alongside your other audio. Stereo, or mono with both sides of the track mixed.

- Click Add..., or drag files onto its window, to add WAV, AIFF, FLAC, MP3, M4A, AAC, CAF or Ogg files. Drag tracks to reorder them.
- Use the play/pause, stop, previous and next buttons, and click the waveform to move through the track.
- The menu over the playlist sets what happens when a track ends: Stop at End, Play Next Track, or Repeat Track.

The playlist and the current track are saved with the preset. Set the Player to Vary by Scene to give each [scene](presets.md) its own. Add... opens your Music folder, or the folder chosen in Preferences, in the Files tab.

### Metronome

Clicks on each beat while the transport plays, at the preset's tempo and in its time signature, with the first beat of each bar higher. Like the Player, it has outputs only, so connect it to the Audio Output node to hear it. Connect it to only some outputs, such as those for your in-ear monitors or headphones, to keep the click out of the main mix.

Its window shows the beats of the bar, with the one it's on lit, and has the [tempo and transport](editor.md), so you can start and stop it there.

- **Volume:** how loud the click is.
- **Clicks:** on every beat while the transport plays (Continuous), or only for the first bar after it starts (Count-in (First Bar Only)). After a count-in, the window says Count-in complete.
- **Accent First Beat:** the first beat of each bar clicks higher. Off, every beat clicks the same.

The transport starts from the beginning of bar 1, so the first click is the first beat of a bar. In a small window, the Metronome shows only the beats and the transport.

## MIDI-learnable controls

See [MIDI control](midi-control.md) for what each plug-in exposes.
