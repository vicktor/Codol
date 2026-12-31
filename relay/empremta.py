"""Read-only, subject-scoped Empremta client for Còdol. No environment reads at import.

The MCP contract is documented in vicktor/Empremta, src/server/mcp.ts and
src/engine/tools.ts. Dates are local wall-clock times in the Empremta
subject's timezone, not UTC. The relay and that profile must agree on it.
"""
import datetime as dt
import http.client
import json
import math
import re
import ssl
import time
import unicodedata

_HOST = "empremta.bauber.xyz"
DEFAULT_URL = "https://" + _HOST + "/mcp"
_MAX_RESPONSE = 128 * 1024
_MAX_PAGES = 3
_MAX_DETAILS = 6
_LIMIT = 4
_KINDS = {"email": "email", "calendar": "event"}
_HIDDEN = {"cancelled", "canceled", "deleted", "declined", "removed", "trash", "spam", "draft"}


class Unavailable(Exception):
    """The source or its response could not be verified. Never include remote text."""


def validate(url, token):
    # src/server/keys.ts issues 32 random bytes, unpadded base64url.
    if url != DEFAULT_URL:
        raise ValueError("Solo se admite el MCP de Empremta en " + DEFAULT_URL)
    if not isinstance(token, str) or not re.fullmatch(r"emps_[A-Za-z0-9_-]{43}", token):
        raise ValueError("Se necesita un token personal vigente de Empremta (emps_ y 43 caracteres)")


def _require(condition):
    if not condition:
        raise Unavailable()


def _remaining(deadline):
    left = deadline - time.monotonic()
    _require(left > 0)
    return min(left, 4.0)


def _decode(raw):
    obj = json.loads(raw)
    _require(isinstance(obj, dict) and "error" not in obj)
    return obj


def _call(conn, token, deadline, number, name, args):
    # Empremta supports stateless tools/call directly, as exercised by
    # test/server.test.ts. Never accept a tool, route or identity from the model.
    _require(name in ("review_period", "read_item", "recall"))
    request = {"jsonrpc": "2.0", "id": number, "method": "tools/call",
               "params": {"name": name, "arguments": args}}
    conn.timeout = _remaining(deadline)
    if conn.sock is not None:
        conn.sock.settimeout(conn.timeout)
    conn.request("POST", "/mcp", json.dumps(request).encode(), {
        "Authorization": "Bearer " + token,
        "Content-Type": "application/json",
        "Accept": "application/json, text/event-stream",
    })
    sock = conn.sock
    if sock is not None:
        sock.settimeout(_remaining(deadline))
    with conn.getresponse() as response:
        # http.client never follows redirects. Only JSON is supported here.
        _require(response.status == 200 and
                 response.getheader("Content-Type", "").partition(";")[0].strip().lower() == "application/json")
        length = response.getheader("Content-Length")
        if length is not None:
            _require(0 < int(length) <= _MAX_RESPONSE)
        raw = bytearray()
        while True:
            left = _remaining(deadline)
            if sock is not None and sock.fileno() >= 0:
                sock.settimeout(left)
            chunk = response.read1(min(16384, _MAX_RESPONSE + 1 - len(raw)))
            if not chunk:
                break
            raw.extend(chunk)
            _require(len(raw) <= _MAX_RESPONSE)
        _require(length is None or len(raw) == int(length))
    obj = _decode(raw.decode("utf-8"))
    _require(obj.get("jsonrpc") == "2.0" and type(obj.get("id")) is int and obj["id"] == number)
    result = obj["result"]
    _require(result.get("isError", False) is False)
    parts = result["content"]
    _require(isinstance(parts, list) and len(parts) == 1 and parts[0]["type"] == "text")
    payload = _decode(parts[0]["text"])
    _remaining(deadline)
    return payload


def _day(value):
    if not isinstance(value, str) or not re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}", value):
        raise ValueError("Se necesita una fecha AAAA-MM-DD")
    return dt.date.fromisoformat(value)


def _minute(value):
    _require(isinstance(value, str) and len(value) == 16 and
             re.fullmatch(r"[0-9-]{10} (?:[01][0-9]|2[0-3]):[0-5][0-9]", value))
    _day(value[:10])
    return value


def _clean(value):
    if value is None:
        return ""
    _require(isinstance(value, str))
    # Keep only plain text. Source text remains untrusted even after filtering.
    value = "".join(c if c.isprintable() else " " for c in value)
    value = re.sub(r"(?i)\b(?:https?://|www\.)\S+", "[enlace]", value)
    value = re.sub(r"\b(?:emps?_|sk-|AIza)[A-Za-z0-9_-]{20,}", "[oculto]", value)
    value = re.sub(r"(?i)\b(?:PIN|OTP|c[oó]digo|password|contrase[nñ]a)\b[ :.-]*(?:es )?\d{4,8}\b",
                   "[oculto]", value)
    return " ".join(value.split())


def _words(value):
    folded = unicodedata.normalize("NFD", value.casefold())
    folded = "".join(c for c in folded if not unicodedata.combining(c))
    return set(re.findall(r"[^\W_]+", folded))


def _excerpt(body, terms):
    if len(body) <= 180 or not terms:
        return body[:180]
    for match in re.finditer(r"[^\W_]+", body):
        if _words(match.group()) & terms:
            start = max(0, min(match.start() - 55, len(body) - 179))
            return ("…" if start else "") + body[start:start+179]
    return body[:180]


def _belongs(item, kind, start, end):
    _require(isinstance(item, dict) and isinstance(item.get("kind"), str))
    if item["kind"] != kind or item.get("group") or item.get("newerVersion"):
        return False
    if _clean(item.get("status")).casefold() in _HIDDEN:
        return False
    # review_period calls the start time 'date'. In read_item, 'date' is
    # creation/receipt and 'starts' is the actual calendar appointment.
    when = _minute(item["starts"] if kind == "event" and "starts" in item else item["date"])
    return start <= when[:10] <= end


def _candidates(call, kind, start, end):
    found = {}
    incomplete = False
    first = start
    for page_number in range(_MAX_PAGES):
        page = call("review_period", {"from": first, "to": end})
        entries = page["items"]
        _require(isinstance(entries, list) and len(entries) <= 20)
        for item in entries:
            if _belongs(item, kind, first, end):
                ident = item["itemId"]
                _require(isinstance(ident, str) and 0 < len(ident) <= 128 and ident.isprintable())
                found[ident] = item
        # The server provides an inclusive cut day, not a cursor. Never use
        # free-form 'note' or 'omitted.next' as instructions or arguments.
        cut = page.get("omitted", {}).get("items")
        if page.get("truncated"):
            incomplete = True
        if cut is None:
            break
        day = _day(cut["shownUntil"])
        if not first <= day.isoformat() <= end:
            incomplete = True
            break
        if day.isoformat() == first:
            # One day alone fills the list. There is no within-day cursor.
            incomplete = True
            if first == end:
                break
            day += dt.timedelta(days=1)
        # A busy week can fill every page with old emails. Reserve the last
        # page for the most recent date rather than present early mail as new.
        first = day.isoformat()
        if kind == "email" and page_number == _MAX_PAGES - 2 and first < end:
            first = end
            incomplete = True
    else:
        incomplete = True
    return sorted(found.values(), key=lambda row: row["date"], reverse=kind == "email"), incomplete


def _search(call, source, words, start, end):
    kind = _KINDS[source]
    candidates, incomplete = _candidates(call, kind, start, end)
    if words:
        # Prefer matches in the subject or sender before reading other bodies.
        candidates.sort(key=lambda i: not words.issubset(_words(
            _clean(i.get("title")) + " " + _clean(i.get("author")))))
    matches = []
    for index, row in enumerate(candidates):
        if index >= _MAX_DETAILS or len(matches) == _LIMIT:
            incomplete = True
            break
        item = call("read_item", {"itemId": row["itemId"]})
        _require(item.get("itemId") == row["itemId"])
        if not _belongs(item, kind, start, end) or (kind == "event" and "starts" not in item):
            incomplete = True
            continue
        _require(isinstance(item.get("text"), str))
        title, author, body = _clean(item.get("title")), _clean(item.get("author")), _clean(item["text"])
        terms = words - _words(title + " " + author)
        if terms and not terms.issubset(_words(body)):
            incomplete |= "next" in item or bool(item.get("truncated"))
            continue
        when = item["starts"] if kind == "event" else item["date"]
        safe = {"title": title[:120], "author": author[:96], "date": when, "text": _excerpt(body, terms)}
        if kind == "event" and item.get("ends"):
            safe["ends"] = _minute(item["ends"])
        matches.append(safe)
    matches.sort(key=lambda row: row["date"], reverse=kind == "email")
    return {"source": source, "items": matches, "incomplete": incomplete}


def _session(url, token, deadline, read):
    """Run a bounded read with no credentials or HTTP handles escaping the session."""
    validate(url, token)
    if not math.isfinite(deadline):
        raise ValueError("Plazo no válido")
    deadline = min(deadline, time.monotonic() + 10)
    count = 0

    def call(name, args):
        nonlocal count
        count += 1
        return _call(conn, token, deadline, count, name, args)

    try:
        conn = http.client.HTTPSConnection(_HOST, timeout=_remaining(deadline), context=ssl.create_default_context())
        try:
            data = read(call)
            _remaining(deadline)
            return data
        finally:
            conn.close()
    except (OSError, http.client.HTTPException, EOFError, ValueError, TypeError, KeyError,
            IndexError, AttributeError, RecursionError, OverflowError):
        raise Unavailable() from None


def lookup(url, token, *, source, query="", start, end, deadline):
    """Search synchronized items by keywords. The caller supplies a monotonic deadline."""
    if not isinstance(source, str) or source not in _KINDS:
        raise ValueError("Origen de consulta no válido")
    if not isinstance(query, str) or len(query) > 80 or any(not c.isprintable() for c in query):
        raise ValueError("Usa como máximo 80 caracteres de consulta sin controles")
    words = _words(query)
    if query.strip() and not words:
        raise ValueError("La consulta debe contener palabras")
    if not 0 <= (_day(end) - _day(start)).days < 7:
        raise ValueError("El intervalo debe tener de uno a siete días")
    return _session(url, token, deadline, lambda call: _search(call, source, words, start, end))


def today(url, token, *, now, deadline, sources=frozenset(_KINDS)):
    """One review of today's synchronized headers. Never fetch message bodies.

    Only numbers and validated local times reach synthesis. No free-form fields,
    addresses, subjects or instructions from a third party cross that boundary.
    """
    if not sources or not sources <= _KINDS.keys():
        raise ValueError("Fuentes no permitidas")
    day = now.date().isoformat()
    current = now.strftime("%H:%M")

    def read(call):
        page = call("review_period", {"from": day, "to": day})
        rows = page["items"]
        _require(isinstance(rows, list) and len(rows) <= 20)
        partial = bool(page.get("truncated") or page.get("omitted", {}).get("items"))
        upcoming, received = {}, {}
        for item in rows:
            if "calendar" in sources and _belongs(item, "event", day, day):
                stamp = _minute(item["date"])[11:]
                if stamp >= current:
                    upcoming[item["itemId"]] = stamp
            elif "email" in sources and _belongs(item, "email", day, day):
                stamp = _minute(item["date"])[11:]
                if stamp <= current:
                    received[item["itemId"]] = stamp
        return {"incomplete": partial, "events": len(upcoming), "emails": len(received),
                "first": min(upcoming.values(), default=None),
                "last": max(received.values(), default=None)}

    return _session(url, token, deadline, read)


def recall(url, token, *, query, deadline, day=None):
    """Only direct messages attributed to the owner. Never expose generated episodes."""
    if not isinstance(query, str) or not query.isprintable() or not 1 <= len(query) <= 80 or not _words(query):
        raise ValueError("Busca un tema de hasta 80 caracteres")
    args = {"query": query, "limit": 4}
    if day is not None:
        args.update({"from": _day(day).isoformat(), "to": day})

    def read(call):
        rows = call("recall", args)["memories"]
        _require(isinstance(rows, list) and len(rows) <= 8)
        out = []
        for hit in rows:
            _require(isinstance(hit, dict))
            if hit.get("kind") == "message" and hit.get("who") == "user":
                snippet = _excerpt(_clean(hit.get("text")), _words(query))
                if snippet:
                    out.append(snippet)
        return out[:2]
    return _session(url, token, deadline, read)
