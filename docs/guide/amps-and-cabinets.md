# Amps and Cabinets

For a guitar or bass amp, use the Guitar Amp or the Bass Amp, or load an amp model in the NAM Loader, then a cabinet in an IR Loader after it. Put pedals, such as [Drive](drive-and-saturation.md), before them, and delay and reverb after.

## Guitar Amp

Five classic tube amps. Choose one with the buttons at the top. Curve solves each one's whole circuit from its schematic: the tubes, the tone controls, the output transformer, the load of its speakers, and the power supply, which sags as you play harder. The schematics leave some parts out, such as the transformers and speakers, so those follow measurements of similar parts, or are estimates.

- **British 100** (Marshall 1959 Super Lead) is a 100 W lead head, the late-1960s design as reissued in the early 1990s: two channels, four EL34 output tubes and no master volume.
- **British 30** (Vox AC30) is a 30 W combo with the top boost, the 1960s design as reissued in the 1990s: chiming when clean, and early to break up. It has four EL84 output tubes and no feedback, so its speakers shape its tone more.
- **American 85** (Fender Twin Reverb, AB763) is an 85 W combo from the 1960s, with four 6L6GC output tubes: loud and clean, with scooped mids, a spring reverb and a tremolo.
- **American 100** (Mesa/Boogie Tremoverb) is a 100 W high gain amp from the 1990s, with a master volume, a spring reverb and a tremolo, and four 6L6GC output tubes.
- **British 80** (Orange OR80) is a head from the 1970s with two EL34 output tubes: a thick, even middle, and a crunch that comes from the driver and the power tubes.
- It has no cabinet: put an **IR Loader** after it, with a cabinet IR.
- The row under the models sets where the guitar is plugged in. British 100 and British 30 have **Bright**, **Normal**, or **Bridged**: both at once, with a short cable between them. **Plug Into** then sets which channel the guitar is in; the cable goes on to the other. The channel at the end of the cable loses some highs, so plugging into **Normal** is a little darker. On British 30, the two channels partly cancel each other's lows, as on the amp.
- British 30's **Vib/Trem** channel bends the pitch with **Vibrato**, or moves the level with **Tremolo**, at one of three speeds. **Depth** sets how strong either is, as a preset inside the amp does.
- American 85's **Vibrato** channel has the **Reverb**, and the **Tremolo**, which the original calls vibrato, with its **Speed** and **Intensity**. **Normal** has neither. **Bright** lifts the highs, more at a low **Volume**.
- American 100 has four modes. **Clean** stays clean until **Gain** is well up, and **Blues** goes from warm to a light distortion. **Vintage** is high gain, held in by the power amp's feedback, and **Modern** has the most gain and no feedback, so it's louder and looser. The modes differ in level: set each with **Master**.
- **Gain** sets American 100's distortion, and most of its range is above 5. **Master** sets how hard the power amp is driven. **Rectifier** at **Tube** lowers the supply's voltage, and lets it sag more as you play harder. **Speed** and **Intensity** show with **Tremolo** on.
- **Bright** and **Normal** are the two channels' volumes. Past about halfway, more volume adds distortion rather than loudness.
- **Treble**, **Middle** and **Bass** affect each other, as on the amp. With a lot of distortion, low **Bass** keeps the sound tight. With all three at 0, American 85 makes hardly any sound, as on the amp.
- **Presence**, on British 100 and American 100, adds highs in the power amp, after the other controls. In American 100's **Modern** mode it does so before the power amp instead.
- **Cut**, on British 30, takes off highs in the power amp: higher is darker.
- **Circuit**, on British 100, chooses between two versions of the amp. **1967** follows a drawing from about that year: much fuller in the lows, with about 10 dB less gain, so it stays clean further up the volume knobs. **Reissue** is the 1990s one, tighter and with more gain.
- British 80's **1972** and **Mid-70s** are two versions of its circuit. **1972** is punchier: it stays clean for longer, then clips hard. **Mid-70s** is softer, and starts to distort earlier.
- **Low Cut**, on British 80, takes out more of the lows at each of its five steps, to tighten the sound. **Boost** adds highs and bite just before the power amp. **Bass** and **Treble** work separately, and there's no **Middle**.
- British 80's **Master** turns down what reaches the power tubes, for a crunch at a lower level. At 10 it does nothing, as on the first of these amps, which had none.
- **Sensitivity**, on British 100, chooses the channel's High or Low jack. **Low** halves the guitar's level.
- **Bypass Cap**, on British 30's bright channel, is a capacitor in the top boost that some later amps were without. **Off** gives the channel about 8 dB less gain, so it stays clean further up the **Bright** knob.
- **Input Level** sets how loud the guitar reaches the amp. To match a guitar plugged into the real amp, set it to your interface's input level at 0 dBFS, in dBu, less 9: +3 dB for 12 dBu.
- **Attenuator**, on British 100, goes between the amp and the speaker, so you can turn the amp up for its distortion and still play quietly: **Off**, or down by up to 30 dB in 3 dB steps. It takes the place of most of the speaker as the amp's load, so the tone changes slightly too. **Output** makes up the level.
- **Output** sets the level out without changing the sound.
- The picture shows the tone of a quiet sound, before any distortion.
- **Oversampling** at **Low**, the default, uses about a quarter of one core, far more than most plug-ins. **High** is cleaner, with less aliasing on high notes played hard, but uses up to half of one.
- It's mono: a stereo input is mixed to mono first.
- The models share the knobs with the same names, so switching models keeps their settings.

## Bass Amp

Two classic bass amps, one with tubes and one solid-state. Choose one with the buttons at the top. As with the Guitar Amp, Curve solves each one's whole circuit from its schematic, with its power amp and supply. The schematics leave some parts out, such as Tube 300's output transformer and speakers, so those follow the data sheets of similar parts, or are estimates.

- **Tube 300** (Ampeg SVT-CL) is a 300 W head in its 1990s form, with six 6550 output tubes: full and warm, with a growl as you push it.
- **Solid-State 400** (Gallien-Krueger 800RB) is a head from the early 1990s, with two power amps, 300 W and 100 W: clean, tight and punchy.
- It has no cabinet: put an **IR Loader** after it, with a bass cabinet's IR, such as an 8x10.
- **Gain**, on Tube 300, sets the preamp's level, and distorts as you turn it up. **Master** sets how hard the power amp is driven, which distorts too when it's high.
- **Middle** lifts or cuts the middle, at the frequency you choose with the buttons from **Mid 220** to **Mid 3k**.
- **Ultra Low** takes out the middle, around 500 Hz, which leaves the lows deeper. **Ultra High** lifts the highs.
- **Clamp** limits what reaches the power amp, as on the amp since 1995. With it **Off**, the power amp can be driven much harder.
- **Volume**, on Solid-State 400, sets the preamp's level. **Boost** drives the preamp's last stage: past about halfway, it growls. With its switch **Off**, it's as if the knob were at 0.
- **Low Cut** takes out rumble, **Contour** takes out the middle, around 500 Hz, and **High Boost** adds edge, more at a low **Volume**.
- **Full Range** plays everything through the 300 W power amp, with **Master** as its level. **Bi-Amp** splits the sound at **X-over**: the lows go to the 300 W power amp and the highs to the 100 W one, with **Lows** and **Highs** as their levels. The two are mixed to one output, so one cabinet IR does for both.
- **Pad**, on Solid-State 400, is for a loud bass, such as an active one: the amp gets about 15 dB less. On Tube 300, **-15 dB** does the same.
- **Bright**, beside **Normal** on Tube 300, is an input that only the older amps with two channels had. It lets fewer lows in, about 10 dB less below 200 Hz, so it's quieter, and the lows distort less.
- **Input Level** sets how loud the bass reaches the amp. To match a bass plugged into the real amp, set it to your interface's input level at 0 dBFS, in dBu, less 9: +3 dB for 12 dBu.
- **Output** sets the level out without changing the sound.
- The picture shows the tone of a quiet sound, before any distortion.
- **Oversampling** at **Low**, the default, uses up to about a fifth of one core for Tube 300, and much less for Solid-State 400. **High** is cleaner, with less aliasing on high notes played hard, but uses about twice as much.
- It's mono: a stereo input is mixed to mono first.
- The models share **Bass** and **Treble**, so switching models keeps their settings.

## NAM Loader

Plays a Neural Amp Modeler model (a .nam file): an amp, a pedal, or an amp with its cabinet, captured from the real thing by a neural network. Thousands are shared for free online, for example on TONE3000. It plays them as the official Neural Amp Modeler plug-in does, so a model sounds the same in Curve. Its input is mono and its output stereo, and Configure Audio I/O can change either; a stereo input is mixed to mono first, as the official plug-in does.

- **Open...** opens a model, or drop one on the window. ◀ and ▶ step to the previous and next model in the same folder, round to the start, and clicking the name lists the folder's models, a folder at a time, with a search of all of them. Before one is open, they look in your Documents folder, or the folder chosen in Preferences, in the Files tab.
- The window shows what kind of model it is, its sample rate, and whether it gives its loudness and the levels it was captured at.
- The preset saves where the file is, not the file itself. If it has moved, the window says File not found, and the input passes through until it's back. Changing model dips the sound for a moment, so it doesn't click. Set the NAM Loader to Vary by Scene to give each [scene](presets.md) its own model.
- A [preset of your own](curve-plugins.md#presets-for-one-plug-in), saved from the bar along the top of the window, keeps which file is open as well as the controls. The Default preset resets the controls and leaves the file open.
- A model of an amp alone, or a pedal, has no cabinet: put an **IR Loader** after it, with a cabinet IR. A model of a full rig, with its cabinet, needs none.
- The NAM Loader has no gate of its own: put a **Noise Gate** after it, with **Sidechain** on and the interface's input connected to its sidechain pins, so it decides from the clean guitar and cuts the noise the model adds as well.
- **Input** sets the level into the model: more drives it harder, as a louder guitar or a booster would.
- **Bass**, **Middle** and **Treble** shape the sound after the model, flat at 5.
- **Output** sets the level out.
- **Output Mode** sets how loud a model plays. Modes a model can't do are dimmed, and have no effect with it.
  - **Raw** plays the model as loud as it comes out.
  - **Normalized**, the default, brings each model to the same loudness, from what the model says it is, so you can switch between models without jumps in level.
  - **Calibrated** plays the model as loud as the captured gear was, from the level the model was captured at and your interface's.
- **Calibrate Input** and the level beside it describe your interface, so they're one setting for every NAM Loader, in every preset. Set the level to your interface's input level at 0 dBFS, in dBu, from its specifications (12 dBu at first). With Calibrate Input on, a model that gives the level it was captured at is driven as the real gear was by the same guitar: Input then adds to that.
- **Slim** appears for a slimmable model, which contains several sizes of network: from its smallest, which uses the least CPU (0%), to all of it (100%, the default). Changing it loads the model again.
- Models are made at one sample rate, nearly always 48 kHz. At 48 kHz there's no latency. At another rate the model runs at its own between two resamplers, which adds a little latency, for example 27 samples at 44.1 kHz, which Curve compensates for; the window then shows both rates and the latency.
- A model uses more CPU than most plug-ins: a standard one a few percent of one core, a large one more.
- Its [Custom Controls](curve-plugins.md#windows) can include Next Model and Previous Model.
- Neural Amp Modeler is an open-source project by Steven Atkinson; the NAM Loader uses its code (MIT License). TONE3000 is a trademark of its owner, which isn't affiliated with Curve.

## IR Loader

Plays an impulse response (IR) from a file. Its output is stereo, from a mono or stereo input. Configure Audio I/O can make it mono.

An IR records how a space or a piece of gear answers a single click, so whatever you play through it sounds as if it were played there: a guitar cabinet and its microphone, a room, a hall, a spring or a plate, or any other IR, including ones you make yourself.

- **Open...** opens an IR, a WAV, AIFF, FLAC or CAF file, or drop one on the window. ◀ and ▶ step to the previous and next IR in the same folder, round to the start, and clicking the name lists the folder's IRs, a folder at a time, with a search of all of them. Before one is open, they look in your Documents folder, or the folder chosen in Preferences, in the Files tab.
- **Channels:** a mono file plays on both sides, and a stereo one left to left and right to right. A four-channel file is true stereo: left to left, left to right, right to left and right to right.
- The window shows the IR's channels, length and sample rate, and its level over time or, for one as short as a cabinet's, its frequency response, which follows Length, Low Cut and High Cut. An IR at another sample rate is converted when it's loaded. Only the first 30 seconds of a longer file are used.
- The preset saves where the file is, not the file itself. If it has moved, the window says File not found, and the input passes through until the file is back or you open another. Set the IR Loader to Vary by Scene to give each [scene](presets.md) its own IR, for example another cabinet for a solo; changing IR crossfades from one to the other.
- A [preset of your own](curve-plugins.md#presets-for-one-plug-in), saved from the bar along the top of the window, keeps which file is open as well as the controls. The Default preset resets the controls and leaves the file open.
- **Overload** adds what a guitar speaker does when it's pushed hard, which an IR can't hold: its lows distort, and at high settings stop getting louder. The louder you play, the more it does. It suits clean and slightly driven sounds, and bass; on a very distorted sound you'll hear less of it. It's modeled on measurements of a typical 12-inch guitar speaker, not on the one in your IR, and it's off at first.
- **Length** sets how much of the IR plays, from its start, to shorten a reverb or a cabinet's ring: below 100% the rest is left off, and what's kept fades out over its last fifth. For a longer IR, such as a reverb, the window shades what's left off.
- **Pre-delay** holds back the IR's sound by up to 250 ms, for space between a note and its reverb.
- **Low Cut** and **High Cut** filter the IR's sound; at the ends of their range they're off.
- **Width** narrows the IR's sound to mono (0%), or widens it up to twice as wide (200%). **Level** sets its level.
- **Auto Level**, on at first, brings each IR to about the level of its input, so you can compare and switch IRs at the same level. Off, an IR is as loud as its file makes it.
- **Mix** sets the input against the IR's sound, from the input alone to the IR's sound alone; in between, for example, it blends a direct guitar with its cabinet.
- Its [Custom Controls](curve-plugins.md#windows) can include Next IR and Previous IR.
- No latency, however long the IR. A long IR, such as a hall, uses more CPU than a short one, such as a cabinet, but even a 10-second true-stereo IR at 96 kHz uses only a few percent of one core.

The product and company names on this page are trademarks of their owners, who aren't affiliated with Curve and don't endorse it. See [Product names](curve-plugins.md#product-names).
