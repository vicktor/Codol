"""Còdol voice relay. Python 3.11+, loopback only, standard library only."""
import base64
import collections
import dataclasses
import functools
import hmac
import http.client
import io
import json
import math
import os
import re
import ssl
import struct
import sys
import threading
import time
import wave
from array import array
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

RATE = 16000
MIN_INPUT = 8000
MAX_INPUT = 256000
MAX_SECONDS = 20
MAX_JSON = 6 * 1024 * 1024
MIME = "application/octet-stream"
PROMPT = (
    "Eres Còdol, un asistente de voz. Responde en el idioma de la persona que habla, "
    "en una o dos frases naturales, con un máximo de 25 palabras. "
    "Si no entiendes la pregunta, pide que la repita. No afirmes haber ejecutado acciones."
)


@dataclasses.dataclass(frozen=True)
class Config:
    token: str = dataclasses.field(repr=False)
    key: str = dataclasses.field(repr=False)
    model: str = "gpt-audio-1.5"
    port: int = 8787
    timeout: int = 20
    concurrency: int = 2
    rpm: int = 12
    max_tokens: int = 512

    def __post_init__(self):
        if not re.fullmatch(r"[a-zA-Z0-9._~-]{32,128}", self.token):
            raise ValueError("CODOL_TOKEN requiere 32–128 caracteres de URL seguros")
        if not re.fullmatch(r"[!-~]{1,512}", self.key) or self.key == self.token:
            raise ValueError("Falta OPENAI_API_KEY o coincide con el token del equipo")
        if not re.fullmatch(r"[a-zA-Z0-9_.-]{1,80}", self.model):
            raise ValueError("CODOL_MODEL inválido")
        for value, lo, hi, name in (
            (self.port, 1, 65535, "CODOL_PORT"), (self.timeout, 2, 60, "CODOL_TIMEOUT"),
            (self.concurrency, 1, 8, "CODOL_CONCURRENCY"), (self.rpm, 1, 120, "CODOL_RPM"),
            (self.max_tokens, 64, 1024, "CODOL_MAX_TOKENS"),
        ):
            if not lo <= value <= hi:
                raise ValueError(f"{name} debe estar entre {lo} y {hi}")

    @classmethod
    def from_env(cls):
        def number(name, default):
            raw = os.getenv(name, str(default))
            if not re.fullmatch(r"[0-9]{1,5}", raw):
                raise ValueError(f"{name} requiere un entero positivo")
            return int(raw)
        return cls(os.getenv("CODOL_TOKEN", ""), os.getenv("OPENAI_API_KEY", ""),
                   os.getenv("CODOL_MODEL", cls.model),
                   number("CODOL_PORT", cls.port), number("CODOL_TIMEOUT", cls.timeout),
                   number("CODOL_CONCURRENCY", cls.concurrency), number("CODOL_RPM", cls.rpm),
                   number("CODOL_MAX_TOKENS", cls.max_tokens))


class RelayError(Exception):
    def __init__(self, status):
        super().__init__(status)
        self.status = status


def wav_input(pcm):
    if sys.byteorder != "little":
        native = array("h", pcm)
        native.byteswap()
        pcm = native.tobytes()
    stream = io.BytesIO()
    with wave.open(stream, "wb") as w:
        w.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        w.writeframes(pcm)
    return stream.getvalue()


@functools.lru_cache(maxsize=512)
def coefficients(rate, phase):
    # Polyphase low-pass FIR. Truncate a windowed sinc to 40 coefficients.
    cutoff = 0.90 * min(1.0, RATE / rate)
    weights = []
    for k in range(-19, 21):
        t = k - phase / RATE
        arg = math.pi * t * cutoff
        sinc = math.sin(arg) / arg if t else 1.0
        win = 0.5 + 0.5 * math.cos(math.pi * t / 20)
        weights.append(sinc * win)
    total = sum(weights)
    return tuple(w / total for w in weights)


def pcm_output(wav):
    with wave.open(io.BytesIO(wav), "rb") as w:
        channels, size, rate, frames, encoding, _ = w.getparams()
        if (rate not in (8000, 12000, 16000, 22050, 24000, 32000, 44100, 48000)
                or size != 2 or channels not in (1, 2) or encoding != "NONE"
                or not 1 <= frames <= rate * MAX_SECONDS):
            raise RelayError(502)
        raw = w.readframes(frames)
    if len(raw) != frames * channels * 2:
        raise RelayError(502)
    # wave.readframes returns native-endian samples. The wire is little endian.
    data = array("h", raw)
    if channels == 2:
        data = array("h", ((data[i] + data[i+1]) // 2 for i in range(0, len(data), 2)))
    if rate != RATE:
        padded = array("h", [0] * 19) + data + array("h", [0] * 20)
        data = array("h")
        for i in range(max(1, (frames * RATE + rate // 2) // rate)):
            start, phase = divmod(i * rate, RATE)
            taps = coefficients(rate, phase)
            v = round(sum(map(float.__mul__, taps, padded[start:start + len(taps)])))
            data.append(max(-32768, min(32767, v)))
    if sys.byteorder != "little":
        data.byteswap()
    return data.tobytes()


def ask_openai(pcm, config):
    # Fixed origin, system trust store, no redirects and no automatic retries.
    payload = {
        "model": config.model, "modalities": ["text", "audio"],
        "audio": {"format": "wav", "voice": "alloy"},
        "store": False, "max_completion_tokens": config.max_tokens,
        "messages": [
            {"role": "system", "content": PROMPT},
            {"role": "user", "content": [{
                "type": "input_audio",
                "input_audio": {"format": "wav", "data": base64.b64encode(wav_input(pcm)).decode("ascii")},
            }]},
        ],
    }
    conn = http.client.HTTPSConnection("api.openai.com", timeout=config.timeout,
                                       context=ssl.create_default_context())
    deadline = time.monotonic() + config.timeout
    try:
        conn.request("POST", "/v1/chat/completions", json.dumps(payload).encode(),
                     {"Authorization": "Bearer " + config.key, "Content-Type": "application/json"})
        sock = conn.sock
        with conn.getresponse() as response:
            if response.status != 200:
                raise RelayError(503 if response.status in (429, 503) else 502)
            buf = bytearray()
            while True:
                left = deadline - time.monotonic()
                if left <= 0:
                    raise TimeoutError
                if sock is not None and sock.fileno() >= 0:
                    sock.settimeout(left)
                chunk = response.read1(min(65536, MAX_JSON + 1 - len(buf)))
                if not chunk:
                    break
                buf.extend(chunk)
                if len(buf) > MAX_JSON:
                    raise RelayError(502)
        choice = json.loads(buf)["choices"][0]
        if choice.get("finish_reason") != "stop":
            raise RelayError(502)
        encoded = choice["message"]["audio"]["data"]
        return pcm_output(base64.b64decode(encoded, validate=True))
    except TimeoutError:
        raise RelayError(504) from None
    except (OSError, http.client.HTTPException, wave.Error, EOFError, ValueError, TypeError,
            KeyError, IndexError, AttributeError, RecursionError, struct.error):
        raise RelayError(502) from None
    finally:
        conn.close()


class Quota:
    def __init__(self, limit):
        self.limit = limit
        self.lock = threading.Lock()
        self.recent = collections.deque()

    def allow(self):
        with self.lock:
            now = time.monotonic()
            while self.recent and self.recent[0] <= now - 60:
                self.recent.popleft()
            if len(self.recent) >= self.limit:
                return False
            self.recent.append(now)
            return True


class VoiceHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    timeout = 8

    def log_message(self, *args):
        pass  # No request lines, auth headers, transcripts or payloads in logs.

    def reply(self, status, pcm=b""):
        self.close_connection = True
        self.send_response_only(status)
        self.send_header("Content-Length", str(len(pcm)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Connection", "close")
        if status == 200:
            self.send_header("Content-Type", MIME)
        if status == 401:
            self.send_header("WWW-Authenticate", "Bearer")
        if status == 405:
            self.send_header("Allow", "POST")
        self.end_headers()
        if pcm:
            self.wfile.write(pcm)

    def send_error(self, code, message=None, explain=None):
        self.reply(405 if code == 501 else code)

    def handle_expect_100(self):
        self.reply(417)
        return False

    def one(self, name):
        values = self.headers.get_all(name, [])
        if len(values) > 1:
            raise RelayError(400)
        return values[0] if values else ""

    def process(self):
        config = self.server.config
        if self.path != "/voice":
            raise RelayError(404)
        auth = self.one("Authorization")
        if not auth.isascii() or not hmac.compare_digest(auth, "Bearer " + config.token):
            raise RelayError(401)
        if any(h in self.headers for h in ("Transfer-Encoding", "Content-Encoding", "Expect")):
            raise RelayError(400)
        if self.one("Content-Type").strip().lower() != MIME:
            raise RelayError(415)
        length = self.one("Content-Length")
        if not length:
            raise RelayError(411)
        if not re.fullmatch(r"[0-9]{1,10}", length):
            raise RelayError(400)
        n = int(length)
        if n > MAX_INPUT:
            raise RelayError(413)
        if n < MIN_INPUT or n % 2:
            raise RelayError(400)
        pcm = self.rfile.read(n)
        if len(pcm) != n or (pcm.startswith(b"RIFF") and pcm[8:12] == b"WAVE"):
            raise RelayError(400)
        if not self.server.quota.allow():
            raise RelayError(429)
        return ask_openai(pcm, config)

    def do_POST(self):
        try:
            result = self.process()
        except RelayError as exc:
            self.reply(exc.status)
        except TimeoutError:
            self.reply(408)
        except Exception:
            self.reply(500)
        else:
            self.reply(200, result)


class VoiceServer(ThreadingHTTPServer):
    def __init__(self, config):
        self.config = config
        self.quota = Quota(config.rpm)
        self.slots = threading.BoundedSemaphore(config.concurrency)
        super().__init__(("127.0.0.1", config.port), VoiceHandler)

    def process_request(self, request, client_address):
        if not self.slots.acquire(blocking=False):
            try:
                request.settimeout(1)
                request.sendall(b"HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\n"
                                b"Content-Length: 0\r\n\r\n")
            finally:
                self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except Exception:
            self.slots.release()
            raise

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self.slots.release()

    def handle_error(self, request, client_address):
        pass  # Never include sensitive exception context.


def main():
    try:
        config = Config.from_env()
    except ValueError as exc:
        raise SystemExit(str(exc)) from None
    with VoiceServer(config) as server:
        print(f"Còdol escuchando en 127.0.0.1:{config.port}/voice", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
