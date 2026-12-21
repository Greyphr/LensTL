"""One-time download/conversion of the offline translation models."""
import os

import torch
import transformers
from ctranslate2.converters import TransformersConverter

# opus-mt ships an old pickle; torch >=2.6 rejects it unless weights_only=False.
_orig_torch_load = torch.load

def _trusted_torch_load(*args, **kwargs):
    kwargs["weights_only"] = False
    return _orig_torch_load(*args, **kwargs)

torch.load = _trusted_torch_load

HERE = os.path.dirname(os.path.abspath(__file__))
# Chinese keeps the unsuffixed model/tokenizer folders.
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

# Whisper model is already in CTranslate2 format.
whisper_dir = os.path.join(HERE, "whisper-base")
if not os.path.isfile(os.path.join(whisper_dir, "model.bin")):
    from huggingface_hub import snapshot_download

    repo = os.environ.get("LENSTL_WHISPER_REPO", "Systran/faster-whisper-base")
    print(f"Downloading {repo} ...", flush=True)
    snapshot_download(repo_id=repo, local_dir=whisper_dir)

print("Done. You can now start the helper (see run_lensTL.bat).")
