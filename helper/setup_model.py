"""
One-time setup: downloads the Opus-MT zh->en model from Hugging Face, converts it to the
fast CTranslate2 int8 format (helper/model) and saves its tokenizer (helper/tokenizer).
Needs internet once; after that the helper runs fully offline.
"""
import os

import torch
import transformers
from ctranslate2.converters import TransformersConverter

# Helsinki-NLP/opus-mt-zh-en ships pytorch_model.bin in an old pickle format.
# PyTorch >=2.6 defaults torch.load(weights_only=True), which rejects it.
# This is a trusted Hugging Face model downloaded for local conversion only.
_orig_torch_load = torch.load

def _trusted_torch_load(*args, **kwargs):
    # Force False: newer transformers/torch pass weights_only=True explicitly.
    kwargs["weights_only"] = False
    return _orig_torch_load(*args, **kwargs)

torch.load = _trusted_torch_load

HERE = os.path.dirname(os.path.abspath(__file__))
MODEL_NAME = os.environ.get("LENSTL_HF_MODEL", "Helsinki-NLP/opus-mt-zh-en")

print(f"Converting {MODEL_NAME} ...", flush=True)
TransformersConverter(MODEL_NAME).convert(os.path.join(HERE, "model"), quantization="int8", force=True)

print("Saving tokenizer ...", flush=True)
transformers.AutoTokenizer.from_pretrained(MODEL_NAME).save_pretrained(os.path.join(HERE, "tokenizer"))

print("Done. You can now start the helper (see run_lensTL.bat).")
