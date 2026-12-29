"""Start the loopback relay and one private Còdol session together."""
import getpass
import os
from pathlib import Path
import secrets
import subprocess
import sys
import threading
import warnings

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "relay"))
import server as relay

PROVIDERS = {"openai": "OpenAI", "gemini": "Gemini"}
APP_ENV = ("HOME", "USER", "LOGNAME", "TMPDIR", "PATH", "LANG", "LC_ALL", "LC_CTYPE",
           "__CF_USER_TEXT_ENCODING")


def session(key, provider="openai", personal_token=None):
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
        if os.getenv(name):
            mapping[name] = os.environ[name]
    if personal_token:
        mapping["CODOL_EMPREMTA_TOKEN"] = personal_token
        if os.getenv("CODOL_EMPREMTA_URL"):
            mapping["CODOL_EMPREMTA_URL"] = os.environ["CODOL_EMPREMTA_URL"]
    config = relay.Config.from_env(mapping)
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
            return subprocess.call([str(HERE / "build/1.4.0/Codol.app/Contents/MacOS/Codol")],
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
        raise SystemExit("Revisa el proveedor, la clave, el modelo, el puerto y, si usas Empremta, "
                         "la dirección y el token personal.") from None


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
