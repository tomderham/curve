# Stereo

## Widener

Makes a mono sound stereo, or a stereo one wider, and keeps it sounding right when the stereo is summed to mono, as on a phone, a club's mono PA, or with **Mono** in the [menu bar panel](menu-bar-panel.md).

Choose a model with the buttons at the top; switching crossfades from one to the other.

- **Double** adds another take of the part, as if you had played or sung it again: its timing drifts and changes with each note, and its tuning and level stray a little, as a real double-tracked part does, rather than a delayed copy that combs and flams.
  - **Guitar** follows each pick, and **Vocal** each syllable, strays further, and turns the double's S sounds down.
  - **Side** puts the dry sound on the left and the double on the right, as two takes panned apart; **Center** keeps the dry sound in the center with a double on each side.
  - **Tightness** goes from a loose take to a tight, rehearsed one, and **Level** sets the double against the dry sound: vocal doubles often sit 6 to 10 dB down.
  - **Mono Fold** sets what the mono sum gets: at 0% the two takes add up like real takes, and at 100% the double is only in the difference between the sides, so in mono you hear exactly the dry sound.
  - **Bass Mono** keeps everything below it in the center; at the bottom it's off.
  - **Quality** sets how Double keeps time. **Live**, the default, has no latency, so the double always comes a little after you. **Studio** holds the dry sound back 30 ms (1,440 samples at 48 kHz), which Curve compensates for, so the double can come before it as well as after, as a real second take does: for backing tracks and recording rather than playing live. Switching to or from Studio, or bypassing it, dips to silence for a moment while the latency changes.
- **Micro-Pitch** is the classic studio doubler: two copies of the sound, one a few cents up on the left and one a few cents down on the right, each a little behind. **Detune** sets how far, up to 50 cents, **Delay L** and **Delay R** how far behind each copy is, from 6 to 50 ms, **Mix** the dry sound against the copies, and **Bass Mono** keeps everything below it in the center.
- **Spread** makes stereo from a mono sound, such as a synth, a keyboard or a guitar, with no delay you can hear: it adds a decorrelated copy to the difference between the sides, which cancels in mono, so the mono sum is always exactly the dry sound. **Amount** sets how wide, and nothing below **Bass Mono** is spread. Each note's attack is kept a little narrower, so it stays sharp and centered.
- **Width** narrows a stereo input to mono (0%), leaves it unchanged (100%), or widens it up to twice as wide (200%). Only the difference between the sides changes, so the mono sum stays the same. Width needs a stereo input, set with Configure Audio I/O. It does nothing to a mono sound, even on a stereo input, and the window says so.
  - **Guard**, on by default, holds the width back over 100% wherever the sides would start to go out of phase with each other, in the lows, mids and highs separately, so the sound doesn't turn hollow.
  - **Bass Mono** makes everything below it mono; at the bottom it's off.
- With a stereo input, Double and Micro-Pitch double what's common to both sides, its center. Micro-Pitch and Double's Center keep the input's own stereo as well; Double's Side puts that center on the left, as a mono take. The output is stereo, from a mono or stereo input. No latency, but for Double's Studio.

## Stereo Utility

Swap left and right, mono sum, left or right only, and stereo width from 0 to 200%. Stereo.

## Pan

Places a mono input in the stereo output, with a pan law of 0, -3, -4.5 or -6 dB at center. With a stereo input, set using Configure Audio I/O, it acts as a balance control.
