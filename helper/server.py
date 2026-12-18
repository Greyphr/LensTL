"""
LensTL offline translation helper.

Runs a small HTTP server on 127.0.0.1 that translates Chinese -> English with a
CTranslate2-converted Marian (Opus-MT) model. LensTL.exe sends it the same JSON that
the DeepL API uses, so no API key or internet connection is needed.

  POST /translate   {"text": ["你好", ...]}  ->  {"translations": [{"text": "Hello"}, ...]}
  GET  /health      -> "ok"

Environment variables (all optional):
  LENSTL_PORT       default 8765
  LENSTL_DEVICE     "cpu" (default, keeps the GPU free for the game) or "cuda"
  LENSTL_THREADS    CPU threads used for translation, default min(8, cpu_count)
  LENSTL_BEAM_SIZE  beam size, default 1 (fast greedy decoding; 2 = slightly better, slower)
"""
import json
import os
import re
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import ctranslate2
import transformers

HERE = os.path.dirname(os.path.abspath(__file__))
MODEL_DIR = os.path.join(HERE, "model")
TOKENIZER_DIR = os.path.join(HERE, "tokenizer")

HOST = "127.0.0.1"
PORT = int(os.environ.get("LENSTL_PORT", "8765"))
DEVICE = os.environ.get("LENSTL_DEVICE", "cpu").lower()
THREADS = int(os.environ.get("LENSTL_THREADS", str(min(8, os.cpu_count() or 4))))
BEAM_SIZE = int(os.environ.get("LENSTL_BEAM_SIZE", "1"))
COMPUTE_TYPE = "int8_float16" if DEVICE == "cuda" else "int8"

# Marian models were trained on single sentences, so we translate sentence by sentence.
SENTENCE_SPLIT = re.compile(r"(?<=[。！？!?…；;])")

if not os.path.isdir(MODEL_DIR) or not os.path.isdir(TOKENIZER_DIR):
    print("Model not found. Run setup_helper.bat first.", file=sys.stderr)
    sys.exit(1)

print(f"Loading model on {DEVICE} ({COMPUTE_TYPE}, {THREADS} threads)...", flush=True)
translator = ctranslate2.Translator(
    MODEL_DIR, device=DEVICE, intra_threads=THREADS, compute_type=COMPUTE_TYPE
)
tokenizer = transformers.AutoTokenizer.from_pretrained(TOKENIZER_DIR)
lock = threading.Lock()


def split_sentences(text):
    parts = [p.strip() for p in SENTENCE_SPLIT.split(text) if p.strip()]
    return parts or [text]


def run_model(sentences):
    sources = [tokenizer.convert_ids_to_tokens(tokenizer.encode(s)) for s in sentences]
    results = translator.translate_batch(sources, beam_size=BEAM_SIZE)
    out = []
    for r in results:
        ids = tokenizer.convert_tokens_to_ids(r.hypotheses[0])
        out.append(tokenizer.decode(ids, skip_special_tokens=True).strip())
    return out


def translate(texts):
    pieces, owner = [], []
    for i, t in enumerate(texts):
        if t.strip():
            for p in split_sentences(t):
                pieces.append(p)
                owner.append(i)
    outs = [""] * len(texts)
    if pieces:
        with lock:
            translated = run_model(pieces)
        for idx, tr in zip(owner, translated):
            outs[idx] = (outs[idx] + " " + tr).strip()
    return outs


class Handler(BaseHTTPRequestHandler):
    def _send(self, code, payload, content_type="application/json"):
        data = payload if isinstance(payload, bytes) else json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", content_type + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path.rstrip("/") == "/health":
            self._send(200, b"ok", "text/plain")
        else:
            self._send(404, {"error": "not found"})

    def do_POST(self):
        if self.path.rstrip("/") != "/translate":
            self._send(404, {"error": "not found"})
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            body = json.loads(self.rfile.read(length).decode("utf-8"))
            texts = body["text"]
            if isinstance(texts, str):
                texts = [texts]
            result = translate(texts)
        except (KeyError, ValueError, TypeError) as e:
            self._send(400, {"error": f"bad request: {e}"})
            return
        except Exception as e:  # model/runtime problem
            self._send(500, {"error": str(e)})
            return
        self._send(200, {"translations": [{"detected_source_language": "ZH", "text": t} for t in result]})

    def log_message(self, *args):  # keep the console quiet
        pass


if __name__ == "__main__":
    translate(["你好"])  # warm-up so the first real request is fast
    server = ThreadingHTTPServer((HOST, PORT), Handler)
    print(f"Ready: http://{HOST}:{PORT}/translate", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
