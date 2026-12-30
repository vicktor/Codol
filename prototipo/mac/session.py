"""Use private pipes for the Mac app, or a loopback relay for the CLI."""
import base64
from collections import deque
from dataclasses import replace
import getpass
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import threading
import time
import uuid
import warnings

HERE = Path(__file__).resolve().parent
# The signed app packages the relay beside this script. Under python -I
# neither launch mode relies on the current working directory.
RELAY = HERE if (HERE / "server.py").is_file() else HERE.parents[1] / "relay"
sys.path.insert(0, str(RELAY))
import server as relay

PROVIDERS = {"openai": "OpenAI", "gemini": "Gemini"}
APP_ENV = ("HOME", "USER", "LOGNAME", "TMPDIR", "PATH", "LANG", "LC_ALL", "LC_CTYPE",
           "__CF_USER_TEXT_ENCODING")


def voice_config(key, provider, personal_token, overrides):
    if provider not in PROVIDERS:
        raise ValueError("Proveedor desconocido.")
    # An explicit map prevents inherited keys from enabling a provider, tool
    # or personal account that wasn't selected for this session.
    mapping = {
        "CODOL_TOKEN": "local_" + secrets.token_urlsafe(32),
        "CODOL_PROVIDER": provider,
        f"{provider.upper()}_API_KEY": key,
    }
    for name in ("CODOL_PORT", "CODOL_MODEL", "CODOL_TTS_MODEL", "CODOL_TIMEOUT"):
        if overrides.get(name):
            mapping[name] = overrides[name]
    for name in ("CODOL_VOICE", "CODOL_PERSONALITY"):
        if name in overrides:
            mapping[name] = overrides[name]
    if personal_token:
        mapping["CODOL_EMPREMTA_TOKEN"] = personal_token
        if overrides.get("CODOL_EMPREMTA_URL"):
            mapping["CODOL_EMPREMTA_URL"] = overrides["CODOL_EMPREMTA_URL"]
    return relay.Config.from_env(mapping)


def gui_config(stream):
    line = stream.readline(4096)
    if not line.endswith(b"\n"):
        raise ValueError
    fields = json.loads(line.decode("utf-8"))
    if (not isinstance(fields, dict) or set(fields) - {"provider", "key", "personal", "voice", "personality"}
            or not {"provider", "key"} <= fields.keys()
            or not all(isinstance(value, str) for value in fields.values())):
        raise ValueError
    options = {"CODOL_" + name.upper(): fields[name] for name in ("voice", "personality") if name in fields}
    return voice_config(fields["key"].strip(), fields["provider"], fields.get("personal", "").strip(), options)


class Dialogue:
    """Private, per-pipe context. Never share turns between wakes or processes."""
    def __init__(self):
        self.turns = deque(maxlen=3)
        self.reset()

    def reset(self):
        self.identifier = None
        self.expires = 0.0
        self.turns.clear()

    def select(self, identifier):
        now = time.monotonic()
        if self.identifier != identifier or now >= self.expires:
            self.reset()
        if not isinstance(identifier, str) or str(uuid.UUID(identifier)) != identifier.lower():
            raise ValueError
        self.identifier = identifier
        # The Mac sends an explicit reset as soon as the conversation ends.
        # This second guard prevents stale turns after a sleep/resume.
        self.expires = now + 90


def gui_request(line, config, quota, dialogue=None):
    hands_free = False
    greeting = False
    try:
        fields = json.loads(line.decode("utf-8"))
        if not isinstance(fields, dict):
            return {"status": 400}
        if dialogue is not None:
            if set(fields) == {"voice", "dialogue"}:
                dialogue.select(fields["dialogue"])
                hands_free = True
            else:
                dialogue.reset()
        if set(fields) == {"reset"} and fields["reset"] is True:
            return {"status": 200}
        if set(fields) == {"greeting"} and fields["greeting"] is True:
            greeting, pcm = True, None
        elif set(fields) == {"summary"} and fields["summary"] is True:
            if not config.empremta_token:
                return {"status": 403}
            pcm = None
        elif (hands_free or set(fields) == {"voice"}) and isinstance(fields.get("voice"), str):
            pcm = base64.b64decode(fields["voice"], validate=True)
            if len(pcm) > relay.MAX_INPUT:
                return {"status": 413}
            if (len(pcm) < relay.MIN_INPUT or len(pcm) % 2
                    or (pcm.startswith(b"RIFF") and pcm[8:12] == b"WAVE")):
                return {"status": 400}
        else:
            return {"status": 400}
    except (ValueError, RecursionError):
        return {"status": 400}
    if not quota.allow():
        return {"status": 429}
    try:
        hints = relay.ReplyHints()
        if hands_free or greeting:
            # The user opts in separately to a manual Empremta request. No
            # personal token, search tool or personal history in automatic mode.
            clean = replace(config, empremta_token="")
            audio, day = relay.answer(pcm, clean, dialogue.turns if hands_free else None,
                                      greeting=greeting, hints=hints)
        else:
            audio, day = relay.answer(pcm, config, hints=hints)
        reply = {"status": 200, "audio": base64.b64encode(audio).decode("ascii"), "day": day}
        if hints.gesture in relay.GESTURES:
            reply["gesture"] = hints.gesture
        return reply
    except relay.RelayError as exc:
        result = {"status": exc.status}
        if exc.code in ("auth", "model", "billing", "quota", "request", "certificate", "network",
                        "timeout", "provider", "audio", "echo"):
            result["error"] = exc.code
        return result
    except Exception:
        # Never pass exception details, upstream data or credentials to the UI.
        return {"status": 500}


def gui_session():
    """Only the owning app holds the pipes. No local listening socket or files."""
    try:
        if sys.stdin.isatty() or sys.stdout.isatty():
            raise ValueError
        stream = sys.stdin.buffer
        config = gui_config(stream)
    except (ValueError, RecursionError):
        error = "Revisa la voz, la personalidad, la clave de API y, si usas Empremta, el token personal."
        print(json.dumps({"error": error}), flush=True)
        return 1
    quota = relay.Quota(config.rpm)
    dialogue = Dialogue()
    print(json.dumps({"ready": True}), flush=True)
    # Foundation can escape each slash in a base64 string. Bound even invalid
    # frames and discard any excess up to the next message boundary.
    limit = 8 * ((relay.MAX_INPUT + 2) // 3) + 128
    while line := stream.readline(limit):
        if not line.endswith(b"\n"):
            while line and not line.endswith(b"\n"):
                line = stream.readline(limit)
            result = {"status": 413}
        else:
            result = gui_request(line, config, quota, dialogue)
        print(json.dumps(result), flush=True)
        del line, result
    return 0


def session(key, provider="openai", personal_token=None):
    config = voice_config(key, provider, personal_token, os.environ)
    # Swift only gets an independent, short-lived credential for the local
    # relay. Neither user-supplied key is put into an environment or argv.
    env = {name: os.environ[name] for name in APP_ENV if name in os.environ}
    env.update(CODOL_TOKEN=config.token, CODOL_PORT=str(config.port),
               CODOL_PROVIDER=provider, CODOL_PERSONAL="1" if personal_token else "0")
    with relay.VoiceServer(config) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            personal = " · Empremta de solo lectura" if personal_token else ""
            print(f"Sesión con {PROVIDERS[provider]}{personal}. Cierra la app para finalizar.", flush=True)
            return subprocess.call([str(HERE / "build/1.7.1/Codol.app/Contents/MacOS/Codol")],
                                   cwd=HERE, env=env)
        finally:
            server.shutdown()
            worker.join()


def choose_provider():
    default = os.getenv("CODOL_PROVIDER", "openai").lower()
    if default not in PROVIDERS:
        default = "openai"
    print("Elige el proveedor que recibirá las grabaciones que confirmes. Puede consumir crédito de API.")
    while True:
        choice = input(f"1  OpenAI    2  Gemini    Intro para {PROVIDERS[default]} > ").strip().lower()
        choice = {"1": "openai", "2": "gemini"}.get(choice, choice or default)
        if choice in PROVIDERS:
            return choice
        print("Elige 1 o 2.")


def choose_personal(provider):
    choice = input("¿Activar Empremta de solo lectura para correo y agenda? [s/N] > ").strip().casefold()
    if choice not in ("s", "sí", "si"):
        return None
    if os.getenv("CODOL_EMPREMTA_URL") not in (None, "", relay.empremta.DEFAULT_URL):
        raise ValueError("Revisa el servidor de Empremta.")
    print("Empremta (empremta.bauber.xyz) recibirá las fechas y las solicitudes de detalle de correos o citas.")
    print(f"{PROVIDERS[provider]} podrá recibir hasta cuatro resultados breves con asuntos, remitentes, "
          "extractos u horarios.")
    print("Còdol no identifica a quien habla. Cualquier persona cerca del Mac podría oír la respuesta.")
    return getpass.getpass("Token personal de Empremta (emps_…) o Intro para cancelar > ").strip()


def main():
    if not sys.stdin.isatty():
        raise SystemExit("Abre Con_IA.command en una terminal interactiva.")
    try:
        provider = choose_provider()
        with warnings.catch_warnings():
            warnings.simplefilter("error", getpass.GetPassWarning)
            key = getpass.getpass(f"Clave API de {PROVIDERS[provider]} o Intro para cancelar > ").strip()
            if not key:
                return 0
            token = choose_personal(provider)
            if token == "":
                return 0
        return session(key, provider, token)
    except (getpass.GetPassWarning, EOFError):
        raise SystemExit("Entrada interrumpida o sin ocultación. Sesión cancelada.") from None
    except OSError as exc:
        raise SystemExit(f"No se pudo iniciar la sesión local ({exc.errno}). "
                         "Comprueba el puerto y el ejecutable de Còdol.") from None
    except ValueError:
        raise SystemExit("Revisa el proveedor, la voz, la personalidad, la clave, el modelo, el puerto y, si usas Empremta, "
                         "la dirección y el token personal.") from None


if __name__ == "__main__":
    try:
        sys.exit(gui_session() if sys.argv[1:] == ["--gui"] else main())
    except KeyboardInterrupt:
        sys.exit(130)
