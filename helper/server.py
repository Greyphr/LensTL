"""
LensTL offline translation helper.

Runs a small HTTP server on 127.0.0.1 that translates Chinese, Japanese, German or Russian -> English with a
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

import subtitles

HERE = os.path.dirname(os.path.abspath(__file__))

HOST = "127.0.0.1"
PORT = int(os.environ.get("LENSTL_PORT", "8765"))
DEVICE = os.environ.get("LENSTL_DEVICE", "cpu").lower()
THREADS = int(os.environ.get("LENSTL_THREADS", str(min(8, os.cpu_count() or 4))))
BEAM_SIZE = int(os.environ.get("LENSTL_BEAM_SIZE", "1"))
COMPUTE_TYPE = "int8_float16" if DEVICE == "cuda" else "int8"

# Marian models were trained on single sentences, so we translate sentence by sentence.
SENTENCE_SPLIT = re.compile(r"(?<=[。！？!?…；;])")
# German and Russian also end sentences with a period followed by a space.
SPACED_SPLIT = re.compile(r"(?<=[!?…;])|(?<=\.)\s+")
LANGUAGES = ("ZH", "JA", "DE", "RU")

print(f"Device: {DEVICE} ({COMPUTE_TYPE}, {THREADS} threads)", flush=True)
models = {}  # language -> (translator, tokenizer), loaded on first use
lock = threading.Lock()


def load_model(lang):
    if lang not in models:
        suffix = "" if lang == "ZH" else "-" + lang.lower()
        model_dir = os.path.join(HERE, "model" + suffix)
        tokenizer_dir = os.path.join(HERE, "tokenizer" + suffix)
        if not os.path.isdir(model_dir) or not os.path.isdir(tokenizer_dir):
            raise RuntimeError(f"{lang} model not found, run Setup")
        print(f"Loading {lang} model...", flush=True)
        models[lang] = (
            ctranslate2.Translator(model_dir, device=DEVICE, intra_threads=THREADS, compute_type=COMPUTE_TYPE),
            transformers.AutoTokenizer.from_pretrained(tokenizer_dir),
        )
    return models[lang]


def split_sentences(text, lang):
    pattern = SPACED_SPLIT if lang in ("DE", "RU") else SENTENCE_SPLIT
    parts = [p.strip() for p in pattern.split(text) if p.strip()]
    return parts or [text]


def run_model(sentences, lang):
    translator, tokenizer = load_model(lang)
    sources = [tokenizer.convert_ids_to_tokens(tokenizer.encode(s)) for s in sentences]
    results = translator.translate_batch(sources, beam_size=BEAM_SIZE)
    out = []
    for r in results:
        ids = tokenizer.convert_tokens_to_ids(r.hypotheses[0])
        out.append(tokenizer.decode(ids, skip_special_tokens=True).strip())
    return out


def translate(texts, lang="ZH"):
    pieces, owner = [], []
    for i, t in enumerate(texts):
        if t.strip():
            for p in split_sentences(t, lang):
                pieces.append(p)
                owner.append(i)
    outs = [""] * len(texts)
    if pieces:
        with lock:
            translated = run_model(pieces, lang)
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
        path = self.path.split("?")[0].rstrip("/")
        if path == "/health":
            self._send(200, b"ok", "text/plain")
        elif path == "/subtitles/latest":
            self._send(200, subtitles.service.latest())
        else:
            self._send(404, {"error": "not found"})

    def do_POST(self):
        path = self.path.split("?")[0].rstrip("/")
        if path == "/subtitles/start":
            try:
                length = int(self.headers.get("Content-Length", "0"))
                body = json.loads(self.rfile.read(length).decode("utf-8")) if length > 0 else {}
                lang = str(body.get("lang") or body.get("source_lang") or "zh")
                subtitles.service.start(lang)
                self._send(200, {"ok": True})
            except Exception as e:
                self._send(400, {"error": f"bad request: {e}"})
            return
        if path == "/subtitles/stop":
            subtitles.service.stop()
            self._send(200, {"ok": True})
            return
        if path != "/translate":
            self._send(404, {"error": "not found"})
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            body = json.loads(self.rfile.read(length).decode("utf-8"))
            texts = body["text"]
            if isinstance(texts, str):
                texts = [texts]
            lang = str(body.get("source_lang") or "ZH").upper()
            if lang not in LANGUAGES:
                raise ValueError(f"unsupported source_lang {lang}")
            result = translate(texts, lang)
        except (KeyError, ValueError, TypeError) as e:
            self._send(400, {"error": f"bad request: {e}"})
            return
        except Exception as e:  # model/runtime problem
            self._send(500, {"error": str(e)})
            return
        self._send(200, {"translations": [{"detected_source_language": lang, "text": t} for t in result]})

    def log_message(self, *args):  # keep the console quiet
        pass


if __name__ == "__main__":
    if os.path.isdir(os.path.join(HERE, "model")):
        translate(["你好"])  # warm-up so the first real request is fast
    server = ThreadingHTTPServer((HOST, PORT), Handler)
    print(f"Ready: http://{HOST}:{PORT}/translate", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
