"""
Auto subtitle generator: listens to the PC's audio output (WASAPI loopback), transcribes speech with
faster-whisper and translates it to English. Runs in a background thread inside the helper server.

  POST /subtitles/start  {"lang": "zh"|"ja"|"de"|"ru"|"auto"}  -> start capturing
  POST /subtitles/stop                                          -> stop
  GET  /subtitles/latest -> {"seq", "text", "age_ms", "running", "error"}

Environment variables (optional):
  LENSTL_WHISPER_MODEL   faster-whisper model name/path, default "base"
  LENSTL_SUB_CHUNK_SEC   audio seconds per transcription chunk, default 3.5
"""
import os
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
WHISPER_DIR = os.path.join(HERE, "whisper-base")
SAMPLE_RATE = 16000
CHUNK_SEC = float(os.environ.get("LENSTL_SUB_CHUNK_SEC", "3.5"))
LANGS = {"zh", "ja", "de", "ru"}


def dedupe(text):
    """Whisper sometimes repeats the same clause twice in one chunk."""
    parts = [p.strip() for p in text.split(",") if p.strip()]
    if len(parts) >= 2 and len(parts) % 2 == 0:
        half = len(parts) // 2
        if [p.lower() for p in parts[:half]] == [p.lower() for p in parts[half:]]:
            return ", ".join(parts[:half])
    return text


class SubtitleService:
    def __init__(self):
        self._lock = threading.Lock()
        self._thread = None
        self._stop = None
        self._seq = 0
        self._text = ""
        self._updated = 0.0
        self._error = ""
        self._lang = "zh"

    def latest(self):
        with self._lock:
            age = int((time.monotonic() - self._updated) * 1000) if self._text else -1
            running = self._thread is not None and self._thread.is_alive()
            return {
                "seq": self._seq,
                "text": self._text,
                "age_ms": age,
                "running": running,
                "error": self._error,
            }

    def start(self, lang="zh"):
        self.stop()
        lang = (lang or "auto").lower()
        if lang in ("zh-hans-cn", "zh-cn", "zh-hans"):
            lang = "zh"
        if lang not in LANGS:
            lang = None  # let Whisper detect the spoken language
        with self._lock:
            self._stop = threading.Event()
            self._error = ""
            self._text = ""
            self._updated = 0.0
            self._lang = lang or ""
            stop_event = self._stop
            thread = threading.Thread(target=self._run, args=(lang, stop_event), daemon=True)
            self._thread = thread
        thread.start()
        return True

    def stop(self):
        with self._lock:
            thread = self._thread
            stop_event = self._stop
            if stop_event is not None:
                stop_event.set()
        if thread is not None and thread.is_alive() and thread is not threading.current_thread():
            thread.join(timeout=5.0)
        with self._lock:
            if self._thread is thread:
                self._thread = None

    def _run(self, lang, stop_event):
        try:
            import numpy as np
            import soundcard as sc
            from faster_whisper import WhisperModel

            model_src = (
                WHISPER_DIR
                if os.path.isfile(os.path.join(WHISPER_DIR, "model.bin"))
                else os.environ.get("LENSTL_WHISPER_MODEL", "base")
            )
            model = WhisperModel(model_src, device="cpu", compute_type="int8")
            speaker = sc.default_speaker()
            if speaker is None:
                raise RuntimeError("No audio output device found")
            mic = sc.get_microphone(id=str(speaker.name), include_loopback=True)

            block = int(SAMPLE_RATE * 0.25)
            need = int(SAMPLE_RATE * CHUNK_SEC)
            last_text = ""
            with mic.recorder(samplerate=SAMPLE_RATE, channels=1, blocksize=block) as rec:
                chunks = []
                total = 0
                while not stop_event.is_set():
                    data = rec.record(numframes=block)
                    if data.ndim > 1:
                        data = data.mean(axis=1)
                    data = data.astype(np.float32, copy=False)
                    chunks.append(data)
                    total += len(data)
                    if total < need:
                        continue
                    audio = np.concatenate(chunks)
                    chunks = []
                    total = 0
                    if float(np.sqrt(np.mean(audio * audio))) < 0.0008:
                        continue  # silence
                    segments, _info = model.transcribe(
                        audio,
                        language=lang,
                        task="translate",
                        beam_size=1,
                        vad_filter=True,
                        condition_on_previous_text=False,
                        without_timestamps=True,
                    )
                    text = " ".join(s.text.strip() for s in segments if s.text.strip()).strip()
                    text = dedupe(text)
                    if text and text != last_text:
                        last_text = text
                        with self._lock:
                            self._seq += 1
                            self._text = text
                            self._updated = time.monotonic()
        except Exception as e:  # missing packages, audio device problem, model download error ...
            with self._lock:
                self._error = f"{type(e).__name__}: {e}"


service = SubtitleService()
