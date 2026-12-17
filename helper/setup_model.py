"""
One-time setup: downloads the Opus-MT zh->en model from Hugging Face, converts it to the
fast CTranslate2 int8 format (helper/model) and saves its tokenizer (helper/tokenizer).
Needs internet once; after that the helper runs fully offline.
"""
import os

import transformers
from ctranslate2.converters import TransformersConverter

HERE = os.path.dirname(os.path.abspath(__file__))
MODEL_NAME = os.environ.get("LENSTL_HF_MODEL", "Helsinki-NLP/opus-mt-zh-en")

print(f"Converting {MODEL_NAME} ...", flush=True)
TransformersConverter(MODEL_NAME).convert(os.path.join(HERE, "model"), quantization="int8", force=True)

print("Saving tokenizer ...", flush=True)
transformers.AutoTokenizer.from_pretrained(MODEL_NAME).save_pretrained(os.path.join(HERE, "tokenizer"))

print("Done. You can now start the helper (see run_lensTL.bat).")
