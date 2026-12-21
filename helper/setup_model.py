"""
One-time setup: downloads the Opus-MT zh/ja/de/ru->en models from Hugging Face, converts it to the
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
# folder suffix -> model. Chinese keeps the original "model" / "tokenizer" folders.
MODELS = {
    "": os.environ.get("LENSTL_HF_MODEL", "Helsinki-NLP/opus-mt-zh-en"),
    "-ja": "Helsinki-NLP/opus-mt-ja-en",
    "-de": "Helsinki-NLP/opus-mt-de-en",
    "-ru": "Helsinki-NLP/opus-mt-ru-en",
}

for suffix, name in MODELS.items():
    model_dir = os.path.join(HERE, "model" + suffix)
    tokenizer_dir = os.path.join(HERE, "tokenizer" + suffix)
    if os.path.isfile(os.path.join(model_dir, "model.bin")) and os.path.isfile(
        os.path.join(tokenizer_dir, "tokenizer_config.json")
    ):
        continue  # already set up

    print(f"Converting {name} ...", flush=True)
    TransformersConverter(name).convert(model_dir, quantization="int8", force=True)

    print("Saving tokenizer ...", flush=True)
    transformers.AutoTokenizer.from_pretrained(name).save_pretrained(tokenizer_dir)

# Auto subtitles: faster-whisper model (multilingual speech -> English). Already in CTranslate2 format.
whisper_dir = os.path.join(HERE, "whisper-base")
if not os.path.isfile(os.path.join(whisper_dir, "model.bin")):
    from huggingface_hub import snapshot_download

    repo = os.environ.get("LENSTL_WHISPER_REPO", "Systran/faster-whisper-base")
    print(f"Downloading {repo} ...", flush=True)
    snapshot_download(repo_id=repo, local_dir=whisper_dir)

print("Done. You can now start the helper (see run_lensTL.bat).")
