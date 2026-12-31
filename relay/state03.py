"""Private household database, ephemeral approvals and server-side sampling."""
import contextlib
import json
import os
from pathlib import Path
import secrets
import sqlite3
import threading
import time

if __package__:
    from . import home03
else:
    import home03


class Error(Exception):
    def __init__(self, status):
        self.status = status


class State:
    def __init__(self, root, home=None, *, clock=time.time):
        folder = Path(root).expanduser()
        folder.mkdir(parents=True, mode=0o700, exist_ok=True)
        if folder.is_symlink() or folder.stat().st_mode & 0o077 or folder.stat().st_uid != os.getuid():
            raise ValueError("CODOL_STATE_DIR requiere un directorio privado del usuario (0700)")
        self.path = folder / "assistant.sqlite3"
        if self.path.is_symlink():
            raise ValueError("Revisa la base de datos de Còdol")
        self.clock, self.home = clock, home
        self.lock = threading.Lock()
        self.pending = {}
        self.monitor_lock = threading.Lock()
        self.stop = threading.Event()
        self.thread = None
        with self.db() as db:
            db.executescript("""
                CREATE TABLE IF NOT EXISTS notes(
                    id TEXT PRIMARY KEY, body TEXT NOT NULL UNIQUE);
                CREATE TABLE IF NOT EXISTS reminders(
                    id TEXT PRIMARY KEY, body TEXT NOT NULL,
                    due INTEGER, place TEXT, inside INTEGER);
                CREATE TABLE IF NOT EXISTS positions(
                    client BLOB NOT NULL, place TEXT NOT NULL, inside INTEGER,
                    PRIMARY KEY(client, place));
                CREATE TABLE IF NOT EXISTS events(
                    id TEXT PRIMARY KEY, kind TEXT NOT NULL, body TEXT NOT NULL, at INTEGER);
                CREATE TABLE IF NOT EXISTS washer(
                    entity TEXT PRIMARY KEY, sample TEXT NOT NULL);
            """)
        self.path.chmod(0o600)

    @contextlib.contextmanager
    def db(self):
        with contextlib.closing(sqlite3.connect(self.path, timeout=2)) as db:
            db.execute("PRAGMA secure_delete=ON")
            with db:
                db.execute("BEGIN IMMEDIATE")
                yield db

    def now(self):
        return int(self.clock())

    def prune(self):
        now = self.now()
        self.pending = {key: pair for key, pair in self.pending.items()
                        if pair[0]["expires"] > now}

    def propose(self, client, kind, preview, data):
        with self.lock:
            self.prune()
            if len(self.pending) >= 48 or sum(c == client for c, _ in self.pending) >= 6:
                raise Error(429)
            action = dict(id=secrets.token_hex(16), kind=kind, preview=preview, expires=self.now() + 120)
            self.pending[client, action["id"]] = action, data
            return action

    def take(self, client, ident, device=False):
        with self.lock:
            self.prune()
            key = client, ident
            if key not in self.pending:
                raise Error(410)
            if device and self.pending[key][0]["kind"] == "draft":
                raise Error(403)
            return self.pending.pop(key)

    def store(self, ident, data):
        with self.db() as db:
            if "forget" in data:
                if not db.execute("DELETE FROM notes WHERE id=? AND body=?",
                                  (data["forget"], data["body"])).rowcount:
                    raise Error(409)
            elif "cancel" in data:
                if not db.execute("DELETE FROM reminders WHERE id=?", (data["cancel"],)).rowcount:
                    raise Error(409)
            elif "due" in data:
                if data["due"] is not None and data["due"] <= self.now():
                    raise Error(410)
                if db.execute("SELECT COUNT(*) FROM reminders").fetchone()[0] >= 100:
                    raise Error(409)
                db.execute("INSERT INTO reminders VALUES (?,?,?,?,?)",
                           (ident, data["body"], data["due"], data.get("place"), data.get("inside")))
            else:
                if db.execute("SELECT COUNT(*) FROM notes").fetchone()[0] >= 100:
                    raise Error(409)
                db.execute("INSERT OR IGNORE INTO notes VALUES (?,?)", (ident, data["body"]))

    def notes(self, reminders=False):
        with self.db() as db:
            if reminders:
                return db.execute("SELECT id,body,due,place,inside FROM reminders ORDER BY due").fetchall()
            return db.execute("SELECT id,body FROM notes ORDER BY rowid DESC").fetchall()

    def emit(self, db, kind, body):
        db.execute("INSERT INTO events VALUES (?,?,?,?)", (secrets.token_hex(16), kind, body, self.now()))

    def deliver(self, db, condition, values):
        for ident, body in db.execute("SELECT id,body FROM reminders WHERE " + condition, values).fetchall():
            self.emit(db, "reminder", body)
            db.execute("DELETE FROM reminders WHERE id=?", (ident,))

    def location(self, client, place, inside):
        # Record transitions, never coordinates. No alert for the first observation.
        with self.db() as db:
            row = db.execute("SELECT inside FROM positions WHERE client=? AND place=?",
                             (client, place)).fetchone()
            if row and row[0] != inside:
                self.deliver(db, "place=? AND inside=?", (place, inside))
            db.execute("INSERT OR REPLACE INTO positions VALUES (?,?,?)", (client, place, inside))

    def feed(self, client, private=True, notifications=False):
        with self.db() as db:
            db.execute("DELETE FROM events WHERE at<=?", (self.now()-7*86400,))
            self.deliver(db, "due<=?", (self.now(),))
            if notifications:
                rows = db.execute("""SELECT id,kind FROM events
                                     WHERE ? OR kind='washer' ORDER BY at,rowid LIMIT 128""", (private,))
                return dict(events=[dict(id=i, kind=k) for i, k in rows], actions=[])
            rows = db.execute("""SELECT id,kind,body,at FROM events
                                 WHERE ? OR kind='washer' ORDER BY at,rowid LIMIT 128""", (private,))
            events = [dict(id=i, kind=k, text=b, at=t) for i, k, b, t in rows]
        with self.lock:
            self.prune()
            actions = [item for (c, _), (item, _data) in self.pending.items()
                       if c == client and (private or item["kind"] in ("light", "cover", "climate"))]
        return dict(events=events, actions=actions)

    def ack(self, ident):
        with self.db() as db:
            db.execute("DELETE FROM events WHERE id=?", (ident,))

    def sample(self, deadline, *, refresh=False):
        if not self.home or not self.home.washer:
            return dict(phase="unknown", power=None)
        with self.monitor_lock:
            with self.db() as db:
                row = db.execute("SELECT sample FROM washer WHERE entity=?", (self.home.washer,)).fetchone()
            prev = json.loads(row[0]) if row else {}
            if not refresh and 0 <= self.now() - prev.get("last", -100) < 15:
                return prev
            result = self.home.sample(deadline)
            data, finished = home03.advance(prev, result, self.now())
            with self.db() as db:
                if finished:
                    self.emit(db, "washer", "La lavadora ha terminado.")
                db.execute("INSERT OR REPLACE INTO washer VALUES (?,?)", (self.home.washer, json.dumps(data)))
            return data

    def observe(self):
        # Runs on the relay only. Due reminders are delivered lazily on the next feed request.
        while not self.stop.is_set():
            try:
                self.sample(time.monotonic() + 4)
            except sqlite3.Error:
                pass  # No credentials or paths in logs. Retry on the next interval.
            self.stop.wait(30)

    def start(self):
        if self.home and self.home.washer and self.thread is None:
            self.thread = threading.Thread(target=self.observe, name="washer", daemon=True)
            self.thread.start()

    def close(self):
        self.stop.set()
        if self.thread is not None:
            self.thread.join(timeout=5)
