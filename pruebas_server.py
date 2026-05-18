#!/usr/bin/env python3
"""
pruebas_server.py
Prototipo en PC: wake word -> responde saludo (print) -> graba audio >= 5s
Luego puede hacer STT y/o enviar texto a Ollama (ejemplo).
"""

from __future__ import annotations

import json
import sys
import time
import wave
from pathlib import Path

try:
    import sounddevice as sd
except Exception:
    sd = None

try:
    import webrtcvad
except Exception:
    webrtcvad = None

try:
    from vosk import Model, KaldiRecognizer
except Exception:
    Model = None
    KaldiRecognizer = None

try:
    import requests
except Exception:
    requests = None

try:
    import numpy as np
except Exception:
    np = None

try:
    from faster_whisper import WhisperModel
except Exception:
    WhisperModel = None

try:
    from huggingface_hub import snapshot_download
except Exception:
    snapshot_download = None

# --- CONFIG ---
SAMPLE_RATE = 16000
FRAME_MS = 20
FRAME_SAMPLES = int(SAMPLE_RATE * FRAME_MS / 1000)
FRAME_BYTES = FRAME_SAMPLES * 2

WAKE_PHRASES = ["hola", "oye", "hey", "ok computadora"]
VOSK_MODEL_URLS = [
    "https://alphacephei.com/vosk/models/vosk-model-small-es-0.42.zip",
    "http://alphacephei.com/vosk/models/vosk-model-small-es-0.42.zip",
]
VOSK_MODEL_PATH = "models/vosk-model-small-es-0.42"
VOSK_MODEL_ZIP = "models/vosk-model-small-es-0.42.zip"
WAKE_MODE = "vosk"  # "vosk" | "manual"

WHISPER_MODEL = "small"
WHISPER_LANGUAGE = "es"
WHISPER_COMPUTE_TYPE = "int8"
WHISPER_MODEL_ID = "Systran/faster-whisper-small"
WHISPER_MODEL_DIR = "models/faster-whisper-small"

SILENCE_SECONDS = 1.2
MAX_RECORD_SECONDS = 20

POST_PROCESS = "ollama"  # "none" | "stt_only" | "ollama"
OLLAMA_URL = "http://127.0.0.1:11434"
OLLAMA_MODEL = "llama3.1:latest"

OUTPUT_DIR = Path(__file__).with_name("captures")
OUTPUT_DIR.mkdir(exist_ok=True)

_vosk_model = None
_whisper_model = None


def ensure_deps_for_audio() -> bool:
    if sd is None:
        print("Missing dependency: sounddevice")
        return False
    if webrtcvad is None:
        print("Missing dependency: webrtcvad")
        return False
    return True


def ensure_deps_for_wake() -> bool:
    if sd is None:
        print("Missing dependency: sounddevice")
        return False
    if Model is None or KaldiRecognizer is None:
        print("Missing dependency: vosk")
        return False
    model_path = ensure_vosk_model()
    if model_path is None:
        print("Vosk model not available.")
        return False
    return True


def ensure_deps_for_stt() -> bool:
    if WhisperModel is None:
        print("Missing dependency: faster-whisper")
        return False
    if np is None:
        print("Missing dependency: numpy")
        return False
    return True


def ensure_whisper_model() -> Path | None:
    model_dir = Path(WHISPER_MODEL_DIR)
    if model_dir.exists():
        return model_dir
    if snapshot_download is None:
        print("Missing dependency: huggingface_hub")
        return None
    model_dir.parent.mkdir(parents=True, exist_ok=True)
    try:
        print(f"Downloading Whisper model: {WHISPER_MODEL_ID}")
        snapshot_download(
            repo_id=WHISPER_MODEL_ID,
            local_dir=str(model_dir),
            local_dir_use_symlinks=False,
        )
    except Exception as exc:
        print(f"Failed to download Whisper model: {exc}")
        return None
    return model_dir if model_dir.exists() else None


def ensure_vosk_model() -> Path | None:
    model_path = Path(VOSK_MODEL_PATH)
    if model_path.exists():
        return model_path

    model_dir = model_path.parent
    model_dir.mkdir(parents=True, exist_ok=True)
    zip_path = Path(VOSK_MODEL_ZIP)

    if zip_path.exists() and zip_path.stat().st_size == 0:
        zip_path.unlink()

    try:
        import zipfile
    except Exception:
        print("Standard library missing for model download.")
        return None

    try:
        if not zip_path.exists():
            for url in VOSK_MODEL_URLS:
                try:
                    print(f"Downloading Vosk model: {url}")
                    download_file(url, zip_path, verify_ssl=True)
                    break
                except Exception as exc:
                    print(f"Download failed: {exc}")
                    if zip_path.exists():
                        zip_path.unlink()
            if not zip_path.exists():
                for url in VOSK_MODEL_URLS:
                    try:
                        print(f"Retry download (no SSL verify): {url}")
                        download_file(url, zip_path, verify_ssl=False)
                        break
                    except Exception as exc:
                        print(f"Download failed (no SSL verify): {exc}")
                        if zip_path.exists():
                            zip_path.unlink()
            if not zip_path.exists():
                return None
        print("Extracting Vosk model...")
        with zipfile.ZipFile(zip_path, "r") as zf:
            zf.extractall(model_dir)
    except Exception as exc:
        if zip_path.exists():
            zip_path.unlink()
        print(f"Failed to download/extract Vosk model: {exc}")
        return None

    if model_path.exists():
        return model_path

    candidates = [
        p for p in model_dir.iterdir() if p.is_dir() and p.name.startswith("vosk-model")
    ]
    if candidates:
        return candidates[0]

    print("Vosk model folder not found after extraction.")
    return None


def download_file(url: str, dest: Path, verify_ssl: bool) -> None:
    import ssl
    import urllib.request
    import shutil

    context = None
    if not verify_ssl:
        context = ssl._create_unverified_context()

    with urllib.request.urlopen(url, context=context) as response, open(dest, "wb") as out:
        shutil.copyfileobj(response, out)


def get_vosk_model():
    global _vosk_model
    if _vosk_model is not None:
        return _vosk_model
    if Model is None:
        return None
    model_path = ensure_vosk_model()
    if model_path is None:
        return None
    _vosk_model = Model(str(model_path))
    return _vosk_model


def get_whisper_model():
    global _whisper_model
    if _whisper_model is not None:
        return _whisper_model
    if WhisperModel is None:
        return None
    model_dir = ensure_whisper_model()
    if model_dir is None:
        return None
    _whisper_model = WhisperModel(
        str(model_dir),
        device="cpu",
        compute_type=WHISPER_COMPUTE_TYPE,
    )
    return _whisper_model


def contains_wake(text: str) -> bool:
    t = text.lower().strip()
    return any(p in t for p in WAKE_PHRASES)


def wait_for_wake_word_manual():
    print("Type wake phrase to simulate wake word (e.g. 'hola')")
    while True:
        try:
            line = input("> ").strip().lower()
        except EOFError:
            return False
        if contains_wake(line):
            return True
        print("No wake word. Try again.")


def wait_for_wake_word_vosk() -> bool:
    if not ensure_deps_for_wake():
        return False
    model = get_vosk_model()
    if model is None:
        print("Vosk model not available.")
        return False

    rec = KaldiRecognizer(model, SAMPLE_RATE)
    print("Listening for wake word...")

    with sd.RawInputStream(
        samplerate=SAMPLE_RATE,
        blocksize=FRAME_SAMPLES,
        dtype="int16",
        channels=1,
    ) as stream:
        while True:
            data, _ = stream.read(FRAME_SAMPLES)
            if not data:
                continue
            chunk = bytes(data)
            if rec.AcceptWaveform(chunk):
                result = json.loads(rec.Result()).get("text", "")
                if contains_wake(result):
                    return True
            else:
                partial = json.loads(rec.PartialResult()).get("partial", "")
                if contains_wake(partial):
                    return True


def record_while_sound() -> bytes:
    if not ensure_deps_for_audio():
        return b""

    vad = webrtcvad.Vad(2)
    frames = []
    silence_ms = 0
    total_ms = 0
    started = False

    print("Recording... (stop on silence)")

    with sd.RawInputStream(
        samplerate=SAMPLE_RATE,
        blocksize=FRAME_SAMPLES,
        dtype="int16",
        channels=1,
    ) as stream:
        while total_ms < int(MAX_RECORD_SECONDS * 1000):
            data, _ = stream.read(FRAME_SAMPLES)
            if not data:
                continue

            chunk = bytes(data)
            is_speech = vad.is_speech(chunk, SAMPLE_RATE)

            total_ms += FRAME_MS
            if is_speech:
                started = True
                frames.append(chunk)
                silence_ms = 0
            elif started:
                frames.append(chunk)
                silence_ms += FRAME_MS
                if silence_ms >= int(SILENCE_SECONDS * 1000):
                    break

    return b"".join(frames)


def save_wav(path: Path, pcm: bytes):
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(pcm)


def transcribe_with_vosk(pcm: bytes) -> str:
    model = get_vosk_model()
    if model is None:
        return ""
    rec = KaldiRecognizer(model, SAMPLE_RATE)
    rec.AcceptWaveform(pcm)
    result = json.loads(rec.Result()).get("text", "")
    return result


def transcribe_with_whisper(pcm: bytes) -> str:
    if not ensure_deps_for_stt():
        return ""
    model = get_whisper_model()
    if model is None:
        return ""
    audio = np.frombuffer(pcm, dtype=np.int16).astype(np.float32) / 32768.0
    segments, _ = model.transcribe(
        audio,
        language=WHISPER_LANGUAGE,
        vad_filter=True,
    )
    text = "".join(segment.text for segment in segments).strip()
    return text


def send_to_ollama(prompt: str):
    if requests is None:
        print("Missing dependency: requests")
        return
    payload = {
        "model": OLLAMA_MODEL,
        "prompt": prompt,
        "stream": False,
    }
    try:
        r = requests.post(f"{OLLAMA_URL}/api/generate", json=payload, timeout=60)
        r.raise_for_status()
        data = r.json()
        print("[Ollama] Response:")
        print(data.get("response", ""))
    except Exception as exc:
        print(f"Ollama error: {exc}")


def main():
    if WAKE_MODE == "manual":
        ok = wait_for_wake_word_manual()
    else:
        ok = wait_for_wake_word_vosk()

    if not ok:
        print("Wake word not detected.")
        return 1

    print("detecto palabra wake word Hola")

    pcm = record_while_sound()
    if not pcm:
        print("No audio recorded.")
        return 1

    ts = time.strftime("%Y%m%d_%H%M%S")
    out_path = OUTPUT_DIR / f"grabacion_{ts}.wav"
    save_wav(out_path, pcm)
    print(f"Saved: {out_path}")

    transcript = transcribe_with_whisper(pcm)
    if not transcript:
        print("No transcript available.")
        return 0

    print(f"Transcripcion: {transcript}")

    send_to_ollama(transcript)

    return 0


if __name__ == "__main__":
    sys.exit(main())
