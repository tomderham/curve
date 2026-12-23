"""Makes the chord detection's Core ML models (see Source/Plugins/ChordModel.h) from a PyTorch checkpoint
of BTC, the bi-directional transformer of Park et al. (ISMIR 2019). Run by hand, by setup.sh.

The network is written out again here, with the features' normalization inside it,
in a form Core ML puts on the Neural Engine whole. The weights are kept in 8 bits, a third of the size or less,
which scores the same (see evaluate.sh).

Usage: python make_model.py CHECKPOINT OUTPUT_FOLDER
"""
import math
import pathlib
import shutil
import sys

import coremltools as ct
import coremltools.optimize.coreml as cto
import numpy as np
import torch
from torch import nn

FRAMES, BINS, CHORDS, WIDTH, HEADS, LAYERS = 108, 144, 170, 128, 4, 8


class Norm(nn.Module):
    def __init__(self):
        super().__init__()
        self.gamma, self.beta = nn.Parameter(torch.ones(WIDTH)), nn.Parameter(torch.zeros(WIDTH))

    def forward(self, x):
        d = x - x.mean(-1, keepdim=True)
        std = torch.sqrt((d * d).sum(-1, keepdim=True) / (WIDTH - 1.0))
        return self.gamma * d / (std + 1e-6) + self.beta


class Attention(nn.Module):
    def __init__(self, mask):
        super().__init__()
        for name in ("query", "key", "value", "output"):
            setattr(self, name + "_linear", nn.Linear(WIDTH, WIDTH, bias=False))
        self.register_buffer("mask", mask, persistent=False)

    def forward(self, x):
        def split(y):
            return y.view(1, FRAMES, HEADS, WIDTH // HEADS).permute(0, 2, 1, 3)

        q = split(self.query_linear(x)) * (WIDTH // HEADS) ** -0.5
        weights = torch.softmax(q @ split(self.key_linear(x)).transpose(-1, -2) + self.mask, -1)
        y = (weights @ split(self.value_linear(x))).permute(0, 2, 1, 3).reshape(1, FRAMES, WIDTH)
        return self.output_linear(y)


class Conv(nn.Module):
    def __init__(self):
        super().__init__()
        self.conv = nn.Conv1d(WIDTH, WIDTH, 3, padding=1)


class FeedForward(nn.Module):
    def __init__(self):
        super().__init__()
        self.layers = nn.ModuleList([Conv(), Conv()])

    def forward(self, x):
        x = x.permute(0, 2, 1)
        for layer in self.layers:
            x = torch.relu(layer.conv(x))
        return x.permute(0, 2, 1)


class Block(nn.Module):
    def __init__(self, mask):
        super().__init__()
        self.multi_head_attention, self.positionwise_convolution = Attention(mask), FeedForward()
        self.layer_norm_mha, self.layer_norm_ffn = Norm(), Norm()

    def forward(self, x):
        x = x + self.multi_head_attention(self.layer_norm_mha(x))
        return x + self.positionwise_convolution(self.layer_norm_ffn(x))


class Layer(nn.Module):
    def __init__(self):
        super().__init__()
        later = torch.triu(torch.full((FRAMES, FRAMES), -1e4), 1)
        self.attn_block, self.backward_attn_block = Block(later), Block(later.T.clone())
        self.linear = nn.Linear(2 * WIDTH, WIDTH)

    def forward(self, x):
        return self.linear(torch.cat((self.attn_block(x), self.backward_attn_block(x)), 2))


class Network(nn.Module):
    def __init__(self, mean, std):
        super().__init__()
        self.mean, self.std = mean, std
        self.embedding_proj = nn.Linear(BINS, WIDTH, bias=False)
        self.self_attn_layers = nn.Sequential(*[Layer() for _ in range(LAYERS)])
        self.layer_norm = Norm()
        self.output_projection = nn.Linear(WIDTH, CHORDS)
        rates = np.exp(np.arange(WIDTH // 2) * -(math.log(1e4) / (WIDTH // 2 - 1)))
        t = np.arange(FRAMES)[:, None] * rates[None]
        timing = np.concatenate([np.sin(t), np.cos(t)], 1)[None]
        self.register_buffer("timing", torch.tensor(timing, dtype=torch.float32), persistent=False)

    def forward(self, x):
        x = self.embedding_proj((x - self.mean) / self.std) + self.timing
        return self.output_projection(self.layer_norm(self.self_attn_layers(x)))


def load(path):
    # weights_only: nothing in the file is run
    scalar = np._core.multiarray.scalar
    allowed = [np.dtype, np.dtypes.Float64DType, np.dtypes.Float32DType, scalar, (scalar, "numpy.core.multiarray.scalar")]
    with torch.serialization.safe_globals(allowed):
        saved = torch.load(path, map_location="cpu", weights_only=True)

    normal = saved.get("normalization") or saved
    weights = {k.replace("self_attn_layers.", "", 1).replace("output_layer.", ""): v
               for k, v in (saved.get("model") or saved["model_state_dict"]).items() if ".lstm." not in k}   # the LSTM is unused
    network = Network(float(normal["mean"]), float(normal["std"]))
    network.load_state_dict(weights, strict=True)
    return network.eval()


def main():
    network, folder = load(sys.argv[1]), pathlib.Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    example = torch.randn(1, FRAMES, BINS) * network.std + network.mean
    with torch.no_grad():
        traced, expected = torch.jit.trace(network, example), network(example).numpy()

    for name, precision, units in (("ChordsNeuralEngine", ct.precision.FLOAT16, ct.ComputeUnit.CPU_AND_NE),
                                   ("ChordsCpu", ct.precision.FLOAT32, ct.ComputeUnit.CPU_ONLY)):
        model = ct.convert(traced, inputs=[ct.TensorType(name="features", shape=example.shape, dtype=np.float32)],
                           outputs=[ct.TensorType(name="scores", dtype=np.float32)],
                           minimum_deployment_target=ct.target.macOS14, compute_precision=precision, compute_units=units)
        smaller = cto.linear_quantize_weights(model, cto.OptimizationConfig(global_config=cto.OpLinearQuantizerConfig(mode="linear_symmetric")))
        model = ct.models.MLModel(smaller.get_spec(), weights_dir=smaller.weights_dir, compute_units=units)
        model.license = "MIT"
        model.short_description = "Chord recognition: BTC (Park et al., ISMIR 2019)"
        target = folder / (name + ".mlmodelc")
        shutil.rmtree(target, ignore_errors=True)
        shutil.copytree(model.get_compiled_model_path(), target)
        difference = np.abs(model.predict({"features": example.numpy()})["scores"] - expected).max()
        print(f"{target}: within {difference:.4f} of PyTorch")


main()
