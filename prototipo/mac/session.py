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


def session(key):
    # The provider key stays in Python. Swift receives an independent session token.
    config = relay.Config(token=secrets.token_urlsafe(32), key=key,
                          model=os.getenv("CODOL_MODEL", relay.Config.model),
                          port=int(os.getenv("CODOL_PORT", "8787")))
    env = {k: v for k, v in os.environ.items()
           if k not in ("OPENAI_API_KEY", "CODOL_TOKEN")}
    env.update(CODOL_TOKEN=config.token, CODOL_PORT=str(config.port))
    with relay.VoiceServer(config) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            print("Servidor local activo. Cierra la app para finalizar la sesión.", flush=True)
            return subprocess.call([str(HERE / "build/1.2.4/Codol.app/Contents/MacOS/Codol")],
                                   cwd=HERE, env=env)
        finally:
            server.shutdown()
            worker.join()


def main():
    if not sys.stdin.isatty():
        raise SystemExit("Abre Con_IA.command en una terminal interactiva.")
    print("Còdol usa la API de OpenAI para las grabaciones que decidas enviar.")
    print("Las consultas pueden consumir crédito. Pulsa Intro sin clave para cancelar.")
    with warnings.catch_warnings():
        warnings.simplefilter("error", getpass.GetPassWarning)
        try:
            key = getpass.getpass("Clave API de OpenAI para esta sesión > ").strip()
        except (getpass.GetPassWarning, EOFError):
            raise SystemExit("No se pudo leer de forma oculta. Sesión cancelada.") from None
    if not key:
        return 0
    try:
        return session(key)
    except OSError as exc:
        raise SystemExit(f"No se pudo iniciar la sesión local ({exc.errno}). "
                         "Comprueba el puerto y el ejecutable de Còdol.") from None
    except ValueError:
        raise SystemExit("Revisa la clave, el puerto y el modelo configurado.") from None


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
