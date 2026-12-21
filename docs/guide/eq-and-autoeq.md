# Headphone EQ and AutoEQ

Curve can set up a Parametric EQ from a measured headphone profile, so you can correct your headphones' frequency response across all your Mac's audio.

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
