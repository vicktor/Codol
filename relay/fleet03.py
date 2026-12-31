"""Còdol OS 0.3. One private relay per household. No payment processing."""
import argparse
import contextlib
import hashlib
import hmac
import json
import os
from pathlib import Path
import re
import secrets
import sqlite3
import time
from urllib.parse import urlencode, urlsplit

PACKS = [
    dict(id="pelusa", name="Pelusa", kind=0, fur="#FFF0D7", accent="#F99142"),
    dict(id="menta", name="Menta", kind=1, fur="#B8FBE0", accent="#41BFC6"),
    dict(id="mora", name="Mora", kind=2, fur="#E7CCFF", accent="#FF82AE"),
]
PERSONAS = [
    dict(id="pelusa", name="Pelusa", description="Cercana, alegre y curiosa."),
    dict(id="brisa", name="Brisa", description="Habla con calma. Da un paso cada vez."),
    dict(id="xispa", name="Xispa", description="Ingeniosa y breve. Usa humor ligero cuando encaje."),
    dict(id="savi", name="Savi", description="Explica el porqué con un ejemplo corto y preciso."),
]
ROUTES = {"/v3/"+p for p in ("pair-code", "pair", "account", "device-revoke", "catalog")}
STATIC = {"index.html": "text/html; charset=utf-8", "style.css": "text/css",
          "build/app.js": "text/javascript", "build/manifest.json": "application/json",
          **{"build/"+name+".bin": "application/octet-stream"
             for name in ("bootloader", "codol_175", "partition-table")}}


def personality(slug):
    return next((p["description"] for p in PERSONAS if p["id"] == slug), "")


class Problem(Exception):
    pass


@contextlib.contextmanager
def database():
    root = os.getenv("CODOL_STATE_DIR", "")
    if not root:
        raise Problem(503)
    folder = Path(root).expanduser()
    folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    if folder.is_symlink() or folder.stat().st_uid != os.getuid() or folder.stat().st_mode & 0o077:
        raise Problem(503)
    path = folder / "devices.sqlite3"
    if path.is_symlink():
        raise Problem(503)
    with contextlib.closing(sqlite3.connect(path, timeout=3)) as db:
        path.chmod(0o600)
        db.execute("PRAGMA secure_delete=ON")
        with db:
            db.execute("BEGIN IMMEDIATE")
            db.execute("CREATE TABLE IF NOT EXISTS codes(digest BLOB PRIMARY KEY, expires INTEGER)")
            db.execute("CREATE TABLE IF NOT EXISTS devices(id TEXT PRIMARY KEY, name TEXT, digest BLOB UNIQUE)")
            db.execute("CREATE TABLE IF NOT EXISTS plan(id INTEGER PRIMARY KEY, label TEXT, enabled INTEGER, expires INTEGER)")
            db.execute("INSERT OR IGNORE INTO plan VALUES(1,'Prototipo',1,0)")
            yield db


def fingerprint(token):
    return hashlib.sha256(token.encode()).digest()


def owner(token, master):
    return bool(master and token and hmac.compare_digest(token.encode(), master.encode()))


def identity(db, token, master):
    if owner(token, master):
        return "master"
    if re.fullmatch(r"[a-zA-Z0-9_-]{43}", token):
        row = db.execute("SELECT id FROM devices WHERE digest=?", (fingerprint(token),)).fetchone()
        if row:
            return row[0]
    raise Problem(401)


def account(db, who):
    plan, enabled, expires = db.execute("SELECT label,enabled,expires FROM plan WHERE id=1").fetchone()
    active = bool(enabled and (not expires or expires > time.time()))
    return dict(name=os.getenv("CODOL_ACCOUNT_NAME", "Mi casa"), plan=plan, active=active,
                expires=expires, id=who, devices=[
                    dict(id=i, name=n, active=t is not None)
                    for i,n,t in db.execute("SELECT id,name,digest FROM devices ORDER BY rowid")
                ])


def authorize(token, master):
    if owner(token, master):
        return True
    if not token or not os.getenv("CODOL_STATE_DIR"):
        return False
    try:
        with database() as db:
            return account(db, identity(db, token, master))["active"]
    except (sqlite3.Error, OSError, Problem):
        return False


def issue(db):
    base = os.getenv("CODOL_PUBLIC_URL", "").rstrip("/")
    url = urlsplit(base)
    if (url.scheme != "https" or not url.hostname or url.username is not None or
            url.query or url.fragment or not re.fullmatch(r"https://[a-zA-Z0-9.:-]+(?:/[a-zA-Z0-9_-]+)*", base)
            or len(base) > 180):
        raise Problem(503)
    code = secrets.token_hex(16)
    until = int(time.time()) + 180
    db.execute("DELETE FROM codes WHERE expires<=?", (time.time(),))
    db.execute("INSERT INTO codes VALUES(?,?)", (fingerprint(code), until))
    return dict(uri="codol://pair?"+urlencode({"server":base,"code":code}), code=code, expires=until)


def valid_name(value):
    return isinstance(value,str) and value.isprintable() and 1 <= len(value.strip()) <= 48


def perform(path, data, token="", master=""):
    if not isinstance(data, dict):
        raise Problem(400)
    with database() as db:
        if path == "/v3/pair":
            code, name = data.get("code"), data.get("name")
            if (set(data) != {"code","name"} or not valid_name(name) or not isinstance(code,str)
                    or not re.fullmatch("[a-f0-9]{32}", code)):
                raise Problem(400)
            if db.execute("DELETE FROM codes WHERE digest=? AND expires>?",
                          (fingerprint(code), time.time())).rowcount != 1:
                raise Problem(401)
            new_id, secret = secrets.token_hex(16), secrets.token_urlsafe(32)
            info = account(db, new_id)
            if not info["active"]:
                raise Problem(403)
            db.execute("INSERT INTO devices VALUES(?,?,?)",(new_id,name.strip(),fingerprint(secret)))
            return dict(id=new_id,token=secret,plan=info["plan"])
        who = identity(db,token,master)
        info = account(db,who)
        if path == "/v3/device-revoke":
            target = data.get("id")
            if set(data) != {"id"} or not isinstance(target,str) or not re.fullmatch("[a-f0-9]{32}",target):
                raise Problem(400)
            if who not in ("master",target):
                raise Problem(403)
            if not db.execute("UPDATE devices SET digest=NULL WHERE id=? AND digest IS NOT NULL",(target,)).rowcount:
                raise Problem(404)
            return {"ok":True}
        if data:
            raise Problem(400)
        if path == "/v3/account":
            return info
        if not info["active"]:
            raise Problem(403)
        if path == "/v3/pair-code" and who == "master":
            return issue(db)
        if path == "/v3/catalog":
            return dict(pets=PACKS,personas=PERSONAS)
        raise Problem(403)


def respond(handler, status, body=b"", mime="application/json"):
    handler.close_connection = True
    handler.send_response_only(status)
    handler.send_header("Content-Type",mime)
    handler.send_header("Content-Length",str(len(body)))
    handler.send_header("Cache-Control","no-store")
    handler.send_header("Connection","close")
    handler.send_header("X-Content-Type-Options","nosniff")
    handler.send_header("Referrer-Policy","no-referrer")
    handler.send_header("Content-Security-Policy",
                        "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; "
                        "img-src 'self' data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'")
    handler.end_headers()
    if body:
        handler.wfile.write(body)


def dispatch(handler, master):
    path = handler.path
    if path not in ROUTES and not path.startswith("/install/"):
        return False
    try:
        if path.startswith("/install/"):
            name = path[len("/install/"):] or "index.html"
            if (not os.getenv("CODOL_WEB_INSTALL") == "1" or handler.command != "GET"
                    or name not in STATIC):
                raise Problem(404)
            resource = Path(__file__).parent / "web03" / name
            if not resource.is_file():
                raise Problem(404)
            respond(handler,200,resource.read_bytes(),STATIC[name])
            return True
        if handler.command != "POST":
            raise Problem(405)
        h = handler.headers
        if (len(h.get_all("Content-Length",[]))!=1 or "Transfer-Encoding" in h or
                len(h.get_all("Authorization",[]))>1 or h.get_content_type()!="application/json" or
                not re.fullmatch(r"[0-9]{1,4}",h["Content-Length"])):
            raise Problem(400)
        n = int(h["Content-Length"])
        if not 2 <= n <= 2048:
            raise Problem(413)
        payload = handler.rfile.read(n)
        if len(payload) != n:
            raise Problem(400)
        auth = h.get("Authorization","")
        result = perform(path,json.loads(payload.decode()),auth[7:] if auth.startswith("Bearer ") else "",master)
        respond(handler,200,json.dumps(result).encode())
    except Problem as exc:
        respond(handler,exc.args[0])
    except (ValueError, RecursionError):
        respond(handler,400)
    except (OSError, sqlite3.Error):
        respond(handler,503)
    return True


def main():
    parser = argparse.ArgumentParser(description="Gestión local del hogar de Empremta")
    sub = parser.add_subparsers(dest="action",required=True)
    sub.add_parser("devices")
    sub.add_parser("pair").add_argument("--qr", metavar="PNG")
    sub.add_parser("revoke").add_argument("id")
    plan = sub.add_parser("plan")
    plan.add_argument("label")
    plan.add_argument("--days",type=int,default=0)
    plan.add_argument("--suspend",action="store_true")
    args = parser.parse_args()
    with database() as db:
        if args.action == "pair":
            if not account(db,"master")["active"]:
                parser.error("Plan inactivo")
            issued = issue(db)
            if args.qr:
                import qrcode
                with open(os.open(args.qr,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600),"wb") as stream:
                    qrcode.make(issued["uri"]).save(stream,format="PNG")
            print(issued["uri"])
        elif args.action == "revoke":
            if not db.execute("UPDATE devices SET digest=NULL WHERE id=?",(args.id,)).rowcount:
                parser.error("Dispositivo desconocido")
        elif args.action == "plan":
            if not valid_name(args.label) or not 0 <= args.days <= 36500:
                parser.error("Nombre o duración inválidos")
            db.execute("UPDATE plan SET label=?,enabled=?,expires=? WHERE id=1",
                       (args.label,not args.suspend,int(time.time())+86400*args.days if args.days else 0))
            db.execute("DELETE FROM codes")
        if args.action != "pair":
            print(json.dumps(account(db,"master"), ensure_ascii=False,indent=2))


if __name__ == "__main__":
    main()
