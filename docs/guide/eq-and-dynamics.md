# EQ and Dynamics

## Parametric EQ

A shortcut to Apple's AUNBandEQ multi-band parametric EQ, often used for calibration. Multi-channel. The same menu can [import a headphone profile or EQ file](eq-and-autoeq.md). Its window shows the EQ as a graph whose bands you can drag, over a live spectrum; see [Adjust the EQ by hand](eq-and-autoeq.md).

## Graphic EQ

A seven-band graphic EQ pedal, for guitar or bass. Choose **Guitar** or **Bass** with the buttons at the top; each keeps its own settings, and switching crossfades from one to the other. The curve above the sliders shows what it does to each frequency, as you set it.

![Graphic EQ, set to boost the mids for a solo](images/graphic-eq@2x.png)

- **Guitar** (Boss GE-7) is modeled on the circuit of a guitar EQ pedal, with bands at 100, 200, 400 and 800 Hz and 1.6, 3.2 and 6.4 kHz. The 6.4 kHz band is a shelf: it lifts or cuts everything above about 4 kHz.
- **Bass** (Boss GE-7B) is modeled on the circuit of the bass version of the same pedal, with bands at 62, 125, 250 and 500 Hz and 1 and 2 kHz. The 4 kHz band is a shelf from about 4 kHz.
- Each slider boosts or cuts its band by up to 15 dB, and its number is how much, at the band's center; the top band, a shelf, reaches about 11 dB on Guitar and 12 dB on Bass. As on the pedal, the bands interact: the further a slider goes, the narrower its band, and neighboring bands add up, so two sliders raised together lift the frequencies between them more than either alone. **Level** sets the output level, from -15 to +15 dB. Double-click a slider to center it.
- For example: raise 800 Hz and 1.6 kHz, and Level a little, for a mid boost to switch on for solos; before a drive, cut 100 and 200 Hz for a tighter low end; after one, cut 3.2 and 6.4 kHz to tame the fizz.
- The pedal's hiss and clipping aren't modeled: it stays clean however far the sliders go. No latency. Multi-channel.

## Exciter

Adds brightness and presence the way a classic studio exciter does. It takes the highs above **Tune**, makes harmonics from them, and mixes only those in with the dry signal. Unlike turning up the treble, it adds new harmonics above the notes rather than making what's there louder, so a dull recording sounds clearer without turning harsh as soon. Quiet and loud playing get the same proportion of harmonics, and the start of each note gets more, which brings out its attack.

- **Tune** sets where the band starts, from 800 Hz to 10 kHz: lower adds presence to vocals and guitars, higher adds air.
- **Drive**, from -24 to +12 dB, sets how hard the highs are driven into the harmonics, whatever the level of your playing: turn it down for a milder, cleaner excitation, or up for more, harder-edged harmonics.
- **Harmonics** goes from subtle and smooth, mostly an octave up, to rich and gritty.
- **Mix** sets how much is added. The dry signal always stays at full level, and a little goes a long way: turn Mix up until you hear the effect, then back it off. 100% is more than most sounds need.
- **Solo** plays only what's added, to hear it on its own while you set the other controls.
- It isn't a treble booster (Drive's Boost), which boosts and clips the whole signal, for a guitar into an amp. The exciter leaves the dry signal as it is and adds to it, so it suits vocals, drums and mixes as well as guitars after the amp.
- 15 samples of latency: the harmonics are made at twice the sample rate, so that they don't fold back as inharmonic tones. Curve compensates for it, and Bypass keeps the same delay so the timing doesn't shift. Multi-channel, each channel on its own.

## Noise Gate

Cuts the noise between notes, such as a guitar's hiss and hum while you're not playing. Put it first in the chain, right after the interface's input, or later in the chain with **Sidechain** (below).

Choose a model with the buttons at the top; switching doesn't interrupt the sound. The meter under the model buttons shows what the gate hears, against where it opens (the bright line) and where it closes (the dim line), with the gain below it. The light beside it is green while the gate is open, amber while it fades a note out, and red when it's closed.

- **Guitar** has two knobs. **Threshold** sets where it opens, and **Decay** how fast it closes once you stop, as the time to fall 60 dB, from 30 ms to 1.5 s. A note that dies away slowly is faded out with it, over the last few dB above the noise, rather than cut off. It opens within a fraction of a millisecond, so the pick's attack comes through whole.
- **Studio** has every control, for drums, vocals and mixing as well as guitar. Its finer controls, **Hysteresis**, **Knee**, **SC HPF**, **SC LPF** and **Lookahead Time**, open from **Advanced**.
  - **Hysteresis** sets how far below **Threshold** it closes, from 0 to 20 dB, so it doesn't flutter on a sound that hovers there.
  - **Ratio** goes up to ∞:1, a gate; lower ratios turn the sound down gradually below the threshold, as an expander, and follow a decaying sound down.
  - **Range** is the most it turns down, from 0 dB to Mute: -10 to -20 dB sounds natural on drums.
  - **Knee** softens the turn at the threshold.
  - **Attack**, from 0.02 to 50 ms, sets how fast it opens: slower for swells.
  - **Hold**, up to 500 ms, keeps it open after the sound falls below where it closes, and **Release**, from 5 ms to 4 s, sets how fast it then closes, as the time to fall 60 dB.
  - **SC HPF** and **SC LPF** filter what the gate listens to, at 24 dB/oct, for example to ignore hum, or a kick drum's bleed into a snare microphone, and **Sidechain Listen** plays what it hears through them.
  - **Link**, on by default, gives every channel one detector, so they open and close together.
- **Calibrate** sets the threshold for you. Mute the strings and press **Start**: it listens to the noise for about 4 seconds. Then play a few single notes, as softly as you ever play. It stops by itself after four notes, or press **Done**. It shows how far your softest notes are above the noise, the threshold it chose, and how long a note that soft rings before the gate fades it. Press **Apply** to use it. **Skip** sets it from the noise alone. If your softest playing is too close to the noise for the gate to tell them apart, it says so: turn the guitar's volume up, or reduce the noise at its source. Calibrate with the setup you play with, since it measures what the gate hears. If the noise later rises 6 dB above what it measured, a dot appears on the Calibrate button.
- **Sidechain**: the gate listens to its sidechain pins instead of its input. To cut the noise a drive or amp sim adds as well as the guitar's, put the gate after them, and connect the interface's input to the sidechain pins too. The gate then decides from the clean guitar, which tells playing from noise far better than a distorted signal does, and cuts whatever noise the chain has added. Curve lines up the sidechain pins with the gate's input, whatever latency the plug-ins in between have. If nothing reaches the sidechain pins, the gate listens to its input instead, and the window says so.
- **Lookahead**, off by default, opens the gate just before each note, so even its first instant comes through. It adds 5 ms of latency (240 samples at 48 kHz), which Curve compensates for; bypassed, the gate adds none. On Studio, **Lookahead Time** sets how early it opens, up to 5 ms; on Guitar it's 2 ms.
- Each model has a default preset, **Guitar Default** and **Studio Default**, which sets its controls back to their defaults; double-click a knob to reset just that one. No latency without Lookahead. Multi-channel; the sidechain pins are mono or stereo.

## Compressor

Two classic compressor pedals, a studio peak limiter, a leveling amplifier, two tube compressors and a clean limiter. Choose one with the buttons at the top; switching crossfades from one to the other.

The meter at the bottom shows how much the gain is being turned down, or, with **Output** selected above it, the output level, as the Meter shows it: RMS, true peak, and a line at the held true peak.

- **OTA** (MXR Dyna Comp) is modeled on a 1970s compressor pedal, built around an OTA (operational transconductance amplifier) chip: a squashed, even sustain, with a click on each note's attack, as the gain comes down a moment after the note starts. **Sensitivity** sets how much quiet notes are brought up, from about 13 to 39 dB. **Output** sets the level. After each note, the gain takes a second or two to come back up.
- **VCA** (Boss CS-3) is modeled on a 1980s compressor pedal, built around a VCA (voltage-controlled amplifier) chip: smoother, with lots of sustain. **Sustain** sets how much quiet notes are brought up, from about 7 to 46 dB. **Attack** sets how quickly the gain comes back up between notes, from about a second down to a tenth of a second: higher keeps more of the pick in each note, even in fast picking, and at the top low notes get a little grit as the gain rides each cycle. **Tone** cuts or boosts the treble, by up to 10 dB. **Level** sets the output level.
- **FET** (UREI 1176) is modeled on the circuit of a 1970s studio peak limiter, whose gain is set by a FET (field-effect transistor): very fast, with some bite, for vocals, bass and drums. It has no threshold: **Input** sets how much it compresses, and **Output** the level afterward, which stays below -1 dBFS with Output at 0 dB. The defaults take up to about 7 dB off playing that peaks around -12 dBFS; turn Input up for more. **Attack**, from 20 to 800 µs, and **Release**, from 50 ms to 1.1 seconds, set how fast the gain comes down and recovers. Lower is faster, the other way round from the original's knobs. **Ratio** goes from 4:1 to 20:1; **All** is the original with every ratio button pressed at once, for an aggressive, pumping sound. With both Attack and Release at their fastest, low notes distort, as the gain follows each cycle. After a long loud passage, the last few dB take about a second to recover, even at the fastest Release.
- **Optical** (UREI LA-3A) is modeled on a solid-state leveling amplifier, whose gain is set by an optical cell, a light panel shining on a photoresistor: gentle and smooth, for vocals, bass and mixes. **Peak Reduction** sets how much it compresses, and **Gain** the level afterward. With **Limit** off, the ratio is about 2.5:1; on, about 4:1 in deep compression. It responds in about a millisecond, recovers halfway in about 200 ms, and then slowly, over a few seconds, or up to 10 after long, heavy compression, as the cell does.
- **Variable-Mu** (Gates Sta-Level) is modeled on a 1950s tube leveling amplifier, its whole circuit from the input transformer to the output transformer: smooth and thick, for vocals, bass and mixes. Its gain is set by a tube that amplifies less as the signal charges the timing capacitors. **Input** sets how much it compresses, and **Output** the level afterward. **Recovery** sets how fast the gain comes back up, from about a second at Fast to several at Slow. With **Double** on, it comes back sooner after brief peaks, but slowly after long, loud passages. **Balance** at 0% has perfectly matched output tubes; higher unmatches them, which adds a little warmth, mostly in the lows. Around 50% is closest to the recordings of a hardware unit it was checked against. The difference is subtle.
- **Tube Opto** (Tube-Tech CL 1B) is modeled on a tube compressor, which has an optical cell like Optical's, but with controls for the timing, and a tube amplifier after it: clean and even, for vocals, bass and acoustic instruments. A steady tone at **Threshold**, from -50 to 0 dBFS, is turned down by 1 dB, and louder sound gradually more. **Ratio** goes from 2:1 to 10:1, and **Gain** sets the level afterward. **Timing** at Fixed clamps down within a few milliseconds and recovers quickly; Manual follows **Attack** and **Release**, where higher is slower; Both clamps down as Fixed does and recovers as Release is set. Loud attacks can go over full scale with Gain turned up.
- **Limiter** is a clean lookahead limiter: its output doesn't go over **Ceiling**, from -12 to 0 dBTP, measured as true peak, as the Meter measures it. **Input** sets the gain into it, from -12 to +24 dB: higher limits more and sounds louder. **Release** sets how fast the gain recovers after brief peaks, from 10 ms to 1 second. After long limiting it recovers up to 5 times more slowly, so sustained material doesn't pump.
- OTA and VCA have **Drive**, from -24 to +12 dB, which sets how hard the signal drives the pedal. They keep the output level about the same, but more Drive compresses sooner and adds more of the circuit's grit.
- **Link**, on by default, gives every channel one detector, so they're all turned down together and the stereo image holds. Turn it off to compress each channel on its own.
- Each model has a default preset, **OTA Default**, **VCA Default**, **FET Default**, **Optical Default**, **Variable-Mu Default**, **Tube Opto Default** and **Limiter Default**, which sets its controls back to their defaults; double-click a knob to reset just that one.
- With **Output**, **Level** or **Gain** at 50%, the output stays below -1 dBFS whatever else you set, even on the hardest attacks. The defaults take about 10 dB off playing that peaks around -12 dBFS; for softer playing, around -24 dBFS, turn Sensitivity, Sustain or Peak Reduction up to about 75%. On Optical, more Peak Reduction also lowers the level, as on the original: bring it back with Gain, which rounds off rather than going over full scale. The Limiter's defaults leave such playing alone and catch only peaks.
- Variable-Mu and Tube Opto work out a whole tube circuit for every sample, so they use more of the processor than the other models.
- Almost no latency (4 samples), except on the Limiter: 2 ms (96 samples at 48 kHz), because it looks ahead. Curve compensates for it, and Bypass keeps the same delay, so bypassing doesn't shift the timing. Switching to or from the Limiter does, slightly. Multi-channel.

## De-Esser

Softens the sharp "s" and "sh" sounds of a voice, and leaves the rest alone. It compares them with how loud the voice has been, so it works the same whether the singer is quiet or loud, and there's no threshold to set.

- **Split**, the default, turns down only the highs, so the voice keeps its body. **Wide** turns down the whole sound for that moment, which can be more natural on speech.
- **Frequency** sets where the harsh sounds start, from 2 to 12 kHz: lower for a low voice, higher for a high one. Turn **Listen** on to hear only what it takes away: it should be the "s" sounds and nothing else. If you hear words in it, turn Frequency up or Sensitivity down.
- **Sensitivity** sets how soft an "s" can be and still be caught. If ordinary words are getting dull, turn it down.
- **Reduction** sets the most it turns them down, up to 20 dB. Too much makes a singer lisp.
- The bar at the bottom shows how much it's turning down now.
- Put it after a compressor, which brings the "s" sounds up, and before a delay or reverb, which would repeat them. No latency. Multi-channel, every channel turned down together.

## Clipper

Hard clips each channel at a ceiling from -50 to 0 dBFS, as a safety guard against EQ boosts, with a clip indicator. It only adds protection when the ceiling is below 0 dBFS. No latency. Multi-channel.

## Volume

A volume pedal, and an automatic volume swell. Choose one with the buttons at the top. Multi-channel, every channel at the same level. No latency, except in Swell with **Every Note**.

- **Curve** sets how the level follows the pedal, or the swell. **Linear** is even, **Audio**, the default, is like a real pedal's audio taper, and **Steep** leaves most of the loudness to the end. A distorted amp or drive evens out the level, so before one the sound seems to arrive early: try **Steep**, or put Volume after it.
- **Pedal** is a volume pedal.
  - **Position** goes from the heel at 0% to the toe at 100%. On the Audio curve halfway is 12 dB down. Map an expression pedal to it with [MIDI Learn](midi-control.md).
  - **Min Volume** sets the level at the heel: Off for silence, or up to 0 dB, so the pedal moves between a quieter and a louder level, for example a rhythm and a solo level.
- **Swell** fades each note in from silence, for violin-like swells without rolling the guitar's volume knob.
  - **Rise** sets how long each note takes to swell in, from 50 ms to 4 seconds.
  - **Sensitivity** sets how soft a note can be and still swell; softer notes stay silent.
  - **Restart** sets what starts the next swell. With **After Pause**, the default, a note stays up until the sound has stopped, so playing again sounds at full level. With **Every Note**, a new note restarts the swell, even over a note that's still ringing, which dips to 20 dB down and swells up again, but a note in the first half of **Rise**, or very close behind the last one, such as the next string of a strummed chord, joins the swell under way. A dying note is held until it's 10 dB under **Sensitivity**, then fades out, ready for the next.
  - Put Swell before a delay or reverb for ambient pads. Position still sets the level, so an expression pedal stays the master volume. With **Every Note** the sound is delayed by 10 ms, which Curve compensates for, so the old note can be turned down before the new one arrives. Bypassed, there's no delay.
- The bar under the knobs shows the gain now.

The product and company names on this page are trademarks of their owners, who aren't affiliated with Curve and don't endorse it. See [Product names](curve-plugins.md#product-names).
