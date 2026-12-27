# NAM Capture's sounds and licenses

What Curve's NAM Capture plays through the plug-ins it captures, beside what it makes itself (see `Source/Plugins/NamCaptureSignal.h`). Both files are copied into the app as they are.

- **`playing.flac`:** 33 clips of guitar and bass, 159 s, one after the other, each as loud as 16 bits allow; their levels are in `NamCaptureSignal.h`. Cut from the recordings in TONE3000's nam-wasm, https://github.com/tone-3000/nam-wasm. MIT: `LICENSE-nam-wasm.txt`.
- **`loudness.wav`:** the sound a model's loudness is measured with, so that it can be compared with other models': `loudness_input.wav` of Neural Amp Modeler, https://github.com/sdatkinson/neural-amp-modeler. MIT: `LICENSE-neural-amp-modeler.txt`.

The trainer (`Source/NamTrainer`) follows Neural Amp Modeler's network, loss and schedule, and auraloss's multi-resolution spectral loss, https://github.com/csteinmetz1/auraloss, written anew for Metal. Apache 2.0: `LICENSE-auraloss.txt`.

Neural Amp Modeler's own training sound isn't used, as no license for it could be found.
