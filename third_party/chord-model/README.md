# The Chords plug-in's model

The chord recognition network that Curve's Chords plug-in runs with Core ML (see `Source/Plugins/ChordModel.h`). It's copied into the app as it is.

- **Network:** BTC, the bi-directional transformer of Jonggwon Park et al., "A Bi-Directional Transformer for Musical Chord Recognition" (ISMIR 2019), https://github.com/jayg996/BTC-ISMIR19. MIT: `LICENSE-BTC.txt`.
- **Weights:** ChordMini's, https://github.com/ptnghia-j/ChordMini, `checkpoints/btc_model_best.pth` at commit `aa6e3a8d7b017f082fd2aaff9329d5c26af49c03` (SHA-256 `e0a12ca6d881f81e01dfb459b4836ec7dac8d8f87b0170a412b5807256b3a1fc`). MIT: `LICENSE-ChordMini.txt`.
- **Changes:** converted to Core ML by `tests/chord-reference/make_model.py`, with the weights in 8 bits. `ChordsNeuralEngine.mlmodelc` computes in half precision, for the Neural Engine, and `ChordsCpu.mlmodelc` in single, for Macs without one.

To make them again, run `sh tests/chord-reference/setup.sh`, which downloads the weights and writes the models to `build/chords/model`. Score them with `sh tests/chord-reference/evaluate.sh --model build/chords/model`, then copy them here.
