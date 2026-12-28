# Headphone EQ and Correction

Headphones rarely sound even, and they put the sound inside your head. Curve can correct both:

- **Parametric EQ** evens out your headphones' frequency response, from a measured profile.
- **Headphone Crossfeed** lets each ear hear a little of the other side, as with speakers.
- **Headphone Speaker Emulation** goes further, and puts two speakers in a room around you.

To use them with more than one preset, put them in [the master](master.md). To correct your Mac's own sound too, see [Loopback and system audio](loopback.md).

## Use an AutoEQ headphone profile

This needs an internet connection.

1. Right-click the editor background and select Curve Plug-ins > Parametric EQ (import from AutoEQ...).
2. In the search box, type your headphone model, such as HD 650 or AirPods.
3. Select a result to see its response curve and filters.
4. Click Use this EQ. Curve creates a Parametric EQ node with those settings.
5. [Connect the node](editor.md) into your chain.
6. Select Save As Preset... to keep it.

To update an existing Parametric EQ node instead, right-click it and select Import EQ from AutoEQ...

If a headphone model is missing, click Sync Index to check for recent additions to the AutoEQ database.

## Fine-tune or find other profiles

- To adjust target curves and sound signature, use [autoeq.app](https://autoeq.app) and export the EQ curve.
- If your headphones aren't listed, you can also try [squig.link](https://squig.link), which has crowd-sourced headphone and IEM measurements.

## Import an EQ file

Curve imports EQ curves from AutoEQ, Squig.link and REW, in `.txt`, `.csv`, `.tsv` or `.eq` files.

- To create a new node, right-click the editor background and select Curve Plug-ins > Parametric EQ (import from file...), or drag the file onto the editor window.
- To update an existing Parametric EQ node, right-click it and select Import EQ from file... You can also drag the file onto its window.

## Adjust the EQ by hand

Double-click the Parametric EQ node to open its window. It shows the EQ as a graph. To have Apple's own window instead, right-click the node and select Plug-in Window Shows, then Native UI.

- The graph shows the EQ's response, as Apple's EQ works it out, with a numbered dot for each band that's on.
- Drag a dot to change its band's frequency and gain. Hold Shift for finer changes.
- Scroll or swipe up on a dot to narrow its band, or down to widen it. You can also pinch.
- Double-click an empty place to switch on a band there. Double-click a dot to switch its band off.
- Right-click a dot to change its band's filter type.
- Behind the response is a live spectrum of the sound going into the EQ, with its scale in dBFS on the right. To show the sound coming out, both or neither, right-click the graph and select Spectrum, then Output, Input and Output, or Off. The choice is saved with the preset.
- The list below the graph shows every band, with its width both as Q and in octaves. Drag a value up or down to change it, or double-click it to type a new one.

To see Apple's window again, click the window's green title-bar button, or right-click the graph and select Show Native UI. Click the green button again to go back to the graph.

## Headphone Crossfeed

On headphones, each ear hears only its own channel. Crossfeed lets each ear also hear the other channel, softer and a little later, the way it would hear the other speaker, for more natural stereo. Stereo.

- **Classic** is a crossfeed with a strong bass blend.
- **Natural** is like speakers at an **Angle** either side of you (15 to 60 degrees), with the delay between the ears of a real head, so sounds sit further out to the sides. A sound in the center comes out exactly as it went in.
- **Amount** sets how much crossfeed.

Use the power button in its window to compare with and without it.

## Headphone Speaker Emulation

Two speakers in a room, on headphones. Choose a model with the buttons at the top. In both, **Ambience** sets how loud the room is against the speakers; all the way down, Off, leaves just the speakers' direct sound. Stereo.

![Headphone Speaker Emulation, with its Natural model](images/speaker-emulation@2x.png)

### Classic

A control room's sound: the Headphone Crossfeed, with a few early reflections and the sound of the room.

- **Size** makes the room's reflections come later and its sound last longer, or the other way.
- **Damping** shortens how long the treble rings, for a deader, darker room.

### Natural

A room you set up. It works out the reflections off each wall, the floor and the ceiling, the room's bass resonances, and how long it rings, all heard through a head measured in an anechoic room. It starts as a well-treated control room: from there, change the room's size, turn Treatment down for a longer-ringing room, or turn Reflections up to hear its walls more clearly.

The room:

- **Width**, **Length** and **Height** set its size.
- **Treatment** sets how much its walls absorb, from bare to heavily treated.
- **Finish** sets what the treatment and floor are made of. **Panels**, porous panels and carpet, take the treble at least as much as the mids, so the sound darkens as it dies away. **Wood**, slatted wood and a wooden floor, takes the mids more than the treble, for a brighter room.
- **Reflections** sets how much of the sound comes back as clear reflections, rather than scattered into the room's sound.
- **Console** adds a mixing console in front of you, whose top reflects some of the speakers' sound up to your ears and blocks some of what comes off the floor.
- **Room EQ** corrects the room's bass, as a control room's EQ would.

The speakers:

- **Monitors** sets their kind: **Mains**, set into the front wall, or **Midfield**, **Coaxial** or **Nearfield** speakers standing at ear height. Mains spread their sound less than the others, and reach lower in the bass.
- **Distance** and **Angle** set where they stand. Each kind of speaker starts at the distance it's usually listened to from, until you set Distance yourself. If the room is too small for a setting, they show what fits instead, and a larger room brings your setting back.
- **Hold Level** keeps the speakers equally loud at any Distance, so moving them away mainly brings up the room. With it off, they get quieter as they move away, as real speakers do.
- With Mains, you sit where Distance puts you. With the others, you sit 38% of the room's length back from the front wall, or further if the speakers need it.

Your head:

- **Head** and **Pinna** fit the measured head to yours: a larger head hears the speakers further apart, and larger ears move the treble's peaks and dips lower.
- Loading one of its [presets](curve-plugins.md#presets-for-one-plug-in) leaves **Head** and **Pinna** as they are, as they fit your head rather than the room.

After a change, Natural shows **Updating…** as it works out the new room, which can take a few seconds in a large, bare one. Until then you hear the settings before.

### How Natural works out its room

Natural doesn't play a recording of a room. It calculates one from your settings, as four impulse responses, from each speaker to each ear, and plays your sound through them with no latency. It assumes that your head stays in one position, facing the same way. They're made of these parts:

- **The direct sound** comes from each speaker's direction, with the differences in time, level and tone between the ears that a dummy head has. They come from the University of York's SADIE II measurements.
- **The first reflections** are worked out by the image-source method: each wall, the floor and the ceiling acts as an acoustic mirror, so a reflection is heard as another speaker behind it. Natural finds every path with up to three bounces, about 40 for each speaker. The path's length sets how late and how quiet it is, each surface it meets absorbs part of it, and the air takes a little treble. Speakers send less treble to the sides, so a path that leaves at an angle is duller. Each reflection then reaches the ears from its own direction, through the head.
- **The surfaces** absorb a different share at each frequency, from published measurements, and from theory in the deepest bass. Bare walls are plasterboard and the bare floor concrete, or parquet with Wood. Treatment covers a growing share of each surface: with mineral-fiber panels, a bass trap on the rear wall and carpet, or, with Wood, slats on the side walls.
- **Scattering** is what a wall sends back in every direction, rather than as a mirror would. Uneven surfaces scatter little in the bass and more higher up, and Natural follows a published curve for it. Reflections sets how strong it is: what a wall scatters is taken from the clear reflections and goes into the diffuse sound.
- **The diffuse sound** is what's left once there are too many reflections to tell apart, coming from everywhere. It's noise, shaped in third-octave bands. Each band dies away in the time that Eyring's reverberation formula gives for the room's size, surfaces and air. How loud it is follows from the distance to the speakers, how widely they spread their sound and how much the room absorbs. It builds up as the first reflections arrive, and it's as alike at the two ears as it is for a real head: nearly the same in the bass, and different in the treble.
- **The room's bass** is worked out separately, as low notes make a room resonate at particular frequencies, which noise can't imitate. Below the Schroeder frequency, about 100 Hz in the room Natural starts with, it follows every reflection until the sound has died away. Added together, they make the room's resonances, and the peaks and dips at your seat. Over the octave above, this blends into the other parts. A large, bare room has millions of these reflections, which is why it takes longest to update.
- **The console** is too small to reflect long waves, so it reflects the mids and treble but little bass. In the same way, it shades you from the mids and treble of reflections that would pass through it.

The room is always a rectangular box, empty but for the console.
