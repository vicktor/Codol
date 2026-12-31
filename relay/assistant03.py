"""Còdol OS 0.3. Intents from the user's turn, never from content returned by a tool."""
import datetime as dt
import re
import time
import unicodedata
from zoneinfo import ZoneInfo

if __package__:
    from . import empremta, home03
    from .state03 import State, Error
else:
    import empremta, home03
    from state03 import State, Error

MADRID = ZoneInfo("Europe/Madrid")
ROUTES = {"/v3/" + name for name in ("assistant", "confirm", "events", "ack", "location", "home", "device")}
folded = home03.folded
NUMBERS = {"un": 1, "una": 1, "uno": 1, "dos": 2, "dues": 2, "tres": 3, "quatre": 4,
           "cuatro": 4, "cinco": 5, "cinc": 5, "seis": 6, "sis": 6, "siete": 7, "set": 7,
           "ocho": 8, "vuit": 8, "nueve": 9, "nou": 9, "diez": 10, "deu": 10, "quince": 15,
           "quinze": 15, "veinte": 20, "vint": 20, "treinta": 30, "trenta": 30,
           "dieciocho": 18, "diecinueve": 19, "veintiuno": 21, "veintiun": 21,
           "veintidos": 22, "veintitres": 23, "veinticuatro": 24, "veinticinco": 25, "veintiseis": 26}


def ascii_text(text):
    decomp = unicodedata.normalize("NFKD", text.upper().replace("’", "'"))
    return " ".join("".join(c for c in decomp if not unicodedata.combining(c)
                           and c not in "¿¡").split())


def short_text(text):
    v = ascii_text(text)
    v = v.replace("'", " ").replace("·", "-")
    if not re.fullmatch(r"[A-Z0-9 .,:?!/@+%*-]{1,108}", v):
        raise Error(422)
    return v


def fields(obj, required=(), optional=()):
    if not isinstance(obj, dict) or set(obj)-set(required)-set(optional) or set(required)-set(obj):
        raise Error(400)


def valid_id(ident):
    if not isinstance(ident, str) or not re.fullmatch(r"[a-f0-9]{32}", ident):
        raise Error(400)
    return ident


def reply(text, action=None):
    return {"text": text, "action": action}


def cleaned(text):
    if not isinstance(text, str) or not text.isprintable() or not 1 <= len(text) <= 512:
        raise Error(400)
    text = " ".join(unicodedata.normalize("NFC", text).split()).strip(" ¿?¡!")
    text = re.sub(r"^(?:(?:hola[, ]+)?(?:c[oòó]dol|pelusa)|por favor|si us plau)[, ]+", "", text, flags=re.I)
    if not folded(text):
        raise Error(422)
    return text


def number(raw):
    return int(raw) if raw.isdigit() and len(raw) <= 5 else NUMBERS.get(folded(raw), 0)


def when_data(text, now, ca):
    """Parse only bounded temporal and place expressions. Missing/ambiguous times need clarification."""
    text = text.strip(" .,")
    place = r"(?:cuando|quan) (salga|llegue|vuelva|surti|arribi|torni) (?:de |del |a |al )?(?:la )?(trabajo|oficina|feina|casa)"
    relative = r"(?:en|dentro de|d['’]aqu[ií] a) (\w+) (minutos?|minuts?|horas?|hores|hora)"
    absolute = r"(?:(hoy|avui|ma[ñn]ana|dem[àa]) )?a (?:las?|les) (\w+)(?::([0-5][0-9]))?"
    for which, expression in enumerate((place, relative, absolute)):
        match = re.search(r"(?:^|[, ]+)(" + expression + r")(?=[, ]+|$)", text, re.I)
        if not match:
            continue
        body = " ".join((text[:match.start()] + " " + text[match.end():]).strip(" .,").split())
        if not body or len(body) > 76:
            return None
        if which == 0:
            verb, location = map(folded, match.groups()[1:])
            inside = verb not in {"salga", "surti"}
            loc = "home" if location == "casa" else "work"
            label = (("Arribar a " if inside else "Sortir de ") + ("casa" if loc == "home" else "la feina")
                     if ca else ("Llegar a " if inside else "Salir de ") + ("casa" if loc == "home" else "la oficina"))
            return f"{label} · {body}", dict(body=body, due=None, place=loc, inside=inside)
        if which == 1:
            raw, unit = match.groups()[1:]
            seconds = number(raw) * (3600 if unit.lower().startswith("h") else 60)
            if not 60 <= seconds <= 7*86400:
                return None
            due = now + seconds
        else:
            day, hour, minute = match.groups()[1:]
            h = number(hour)
            if h > 23 or not h and hour not in ("0", "00"):
                return None
            day = folded(day or "")
            target = dt.datetime.fromtimestamp(now, MADRID).replace(
                hour=h, minute=int(minute or 0), second=0, microsecond=0, fold=0)
            if day in ("manana", "dema") or not day and target.timestamp() <= now:
                target += dt.timedelta(days=1)
            due = int(target.timestamp())
            if (due <= now or target.replace(fold=1).utcoffset() != target.utcoffset()
                    or dt.datetime.fromtimestamp(due, MADRID) != target):
                return None
        label = dt.datetime.fromtimestamp(due, MADRID).strftime("%d/%m %H:%M")
        return f"{label} - {body}", dict(body=body, due=due)
    return None


def personal(config, source, words, ca, now, deadline):
    today = dt.datetime.fromtimestamp(now, MADRID).date()
    yesterday = bool(re.search(r"\b(ayer|ahir)\b", words))
    tomorrow = bool(re.search(r"\b(manana|dema)\b", words))
    day = today + dt.timedelta(days=int(tomorrow)-int(yesterday))
    topic = re.search(r"\b(?:sobre|acerca de|de parte de|relacionado con|correu de|correo de|correos de|correus de) (.+)$", words)
    query = topic[1] if topic else ""
    query = re.sub(r" (?:de )?(?:hoy|avui|ayer|ahir|manana|dema)$", "", query)
    if query in ("hoy", "avui", "ayer", "ahir", "manana", "dema"):
        query = ""
    if len(query) > 80:
        raise Error(422)
    until = min(deadline, time.monotonic() + 6)
    try:
        if source == "memory":
            if not query:
                return reply("Sobre quin tema?" if ca else "¿Sobre qué tema?")
            entries = empremta.recall(config.empremta_url, config.empremta_token, query=query,
                                      day=day.isoformat() if yesterday or {"hoy", "avui"} & set(words.split()) else None,
                                      deadline=until)
            if entries:
                return reply(("Vas dir " if ca else "Dijiste ") + " ".join("«"+v+"»" for v in entries))
            return reply("No trobo cap missatge teu." if ca else "No encuentro mensajes tuyos sobre ese tema.")
        start, end = day, day
        if source == "email" and day == today and not re.search(r"\b(hoy|avui)\b", words):
            start -= dt.timedelta(days=6)
        elif source == "calendar" and re.search(r"\b(semana|setmana)\b", words):
            end += dt.timedelta(days=6)
        data = empremta.lookup(config.empremta_url, config.empremta_token, source=source,
                                query=query, start=start.isoformat(), end=end.isoformat(), deadline=until)
    except (empremta.Unavailable, ValueError, OSError):
        return reply("No he pogut consultar Empremta." if ca else "No he podido consultar Empremta.")
    items = data["items"]
    if source == "email" and re.search(r"\b(ultimo|ultim|ultima|darrer)\b", words):
        items = items[:1]
    if source == "calendar" and re.search(r"\b(proxima|siguiente|seguent)\b", words):
        minute = dt.datetime.fromtimestamp(now, MADRID).strftime("%Y-%m-%d %H:%M")
        items = [i for i in items if i["date"] >= minute][:1]
    result = []
    for row in items[:3]:
        title = row["title"] or row["author"] or "—"
        result.append(row["date"][5:] + " «" + title[:70] + "»")
    if len(items) == 1 and re.search(r"\b(lee|llegeix|resume|resumeix|dice|diu)\b", words):
        result.append("«" + items[0]["text"][:150] + "»")
    partial = data["incomplete"] or len(items) > 3
    label = "Empremta (parcial)" if partial else "Empremta"
    if source == "email" and re.search(r"\b(importante|importantes|important|importants|urgente|urgent)\b", words):
        label += ". Sense classificar la prioritat" if ca else ". Sin clasificar la prioridad"
    nothing = "No veig coincidències sincronitzades." if ca else "No veo coincidencias sincronizadas."
    return reply(label + ". " + (". ".join(result) or nothing))


class Assistant:
    def __init__(self, state, *, allow_recall=False):
        self.state, self.allow_recall = state, allow_recall

    @classmethod
    def from_env(cls, env):
        if not env.get("CODOL_STATE_DIR"):
            return None
        return cls(State(env["CODOL_STATE_DIR"], home03.Home.from_env(env)),
                   allow_recall=env.get("CODOL_EMPREMTA_MEMORY") == "1")

    def snapshot(self, deadline):
        home = self.state.home
        status = self.state.sample(deadline)
        lamps = [{"name": name, "state": home.light(name, deadline)} for name in home.lights] if home else []
        covers = [{"name": n, "state": home.cover(n, deadline)} for n in home.covers] if home else []
        climates = []
        if home:
            for n in home.climates:
                current, target = home.climate(n, deadline)
                climates.append(dict(name=n, current=current, target=target))
        return dict(lights=lamps, washer=status["phase"], power=status["power"],
                    covers=covers, climates=climates)

    def confirm(self, client, ident, accept, device=False):
        if type(accept) is not bool:
            raise Error(400)
        action, data = self.state.take(client, valid_id(ident), device and accept)
        ca = data["ca"]
        if not accept:
            return reply("Acció anul·lada." if ca else "Cancelado.")
        kind = action["kind"]
        if kind == "draft":
            return reply("Revisa l'esborrany a Android." if ca else "Revisa el borrador en Android.")
        if kind in ("cover", "climate"):
            deadline = time.monotonic() + 6
            operation = self.state.home.set_cover if kind == "cover" else self.state.home.set_temperature
            try:
                verified = operation(data["name"], data["target"], deadline)
            except home03.Unavailable:
                verified = False
            if not verified:
                return reply("No puc verificar el canvi." if ca else "No he podido verificar el cambio.")
            if kind == "cover":
                return reply("Ordre de persiana acceptada." if ca else "Orden de persiana aceptada.")
            return reply("Temperatura ajustada.")
        if kind == "light":
            try:
                verified = self.state.home.set_light(data["labels"], data["state"], time.monotonic()+5)
            except home03.Unavailable:
                verified = False
            if not verified:
                return reply("No puc verificar les llums." if ca else "No he podido verificar las luces.")
            return reply(("Llums enceses." if ca else "Luces encendidas.") if data["state"] == "on"
                         else ("Llums apagades." if ca else "Luces apagadas."))
        self.state.store(ident, data)
        if "forget" in data or "cancel" in data:
            return reply("Eliminat." if ca else "Eliminado.")
        if kind == "memory":
            return reply("Record desat." if ca else "Recuerdo guardado.")
        return reply("Recordatori desat." if ca else "Recordatorio guardado.")

    def propose(self, client, kind, preview, data, ca, device):
        if kind != "draft":
            preview = preview.replace("·", "-")
            if device:
                try:
                    short_text(preview)
                except Error:
                    return reply("Prova una frase més curta." if ca else "Prueba con una frase más corta.")
        action = self.state.propose(client, kind, preview, dict(data, ca=ca))
        if kind == "draft":
            return reply("Revisa l'esborrany a Android." if ca else "Revisa el borrador en Android.", action)
        question = "Vols confirmar aquesta acció?" if ca else "¿Confirmas la acción en pantalla?"
        return reply(question, action)

    def light(self, client, words, ca, deadline, device):
        home = self.state.home
        if not home or not home.lights:
            return reply("Configura els llums a Home Assistant." if ca else "Configura las luces en Home Assistant.")
        match = re.fullmatch(
            r"(?:(?:me puedes |puedes |pots |em pots |podrias |me podrias )?"
            r"(enciende|enciendeme|encender|encen|encendre|apaga|apagame|apagar|prende|prender|pon|posa)"
            r"(?: me)? )?(?:(?:esta|estan) )?(?:(?:encendid[oa]s?|encesos|ences|apagada?s?|apagats?) )?"
            r"(?:(?:todas |tots |totes )?(?:la |el |los |las |els |les ))?"
            r"(luz|luces|llum|llums)(?: (?:de la |de l |del |de |d |al |a la |en el |en la )?(.+))?", words)
        if not match:
            return reply("Digues el nom del llum." if ca else "Indica el nombre de la luz.")
        verb, noun, area = match.groups()
        area = re.sub(r"(?:^| )(?:por favor|si us plau)$", "", area or "").strip()
        names = [name for name in home.lights if folded(name) == area]
        if not names:
            translate = {"salo": "salon", "salon": "salo", "cuina": "cocina", "cocina": "cuina"}
            names = [name for name in home.lights if folded(name) == translate.get(area)]
        if not area and (noun in ("luces", "llums") or len(home.lights) == 1):
            names = list(home.lights)
        if not names:
            return reply(("Tria " if ca else "Elige ") + ", ".join(home.lights))
        if not verb:
            desc = ({"on": "encès", "off": "apagat", "unknown": "sense dades"} if ca
                    else {"on": "encendida", "off": "apagada", "unknown": "sin datos"})
            return reply(". ".join(f"{n} {desc[home.light(n, deadline)]}" for n in names))
        off = verb.startswith("apaga")
        operation = ("Apagar" if off else "Encendre" if ca else "Encender")
        return self.propose(client, "light", operation + " " + ", ".join(names),
                            dict(labels=names, state="off" if off else "on"), ca, device)

    def comfort(self, client, words, ca, deadline, device):
        home = self.state.home
        cover = "persiana" in words.split()
        targets = (home.covers if cover else home.climates) if home else {}
        if not targets:
            return reply("Configura Home Assistant.")
        labels = [n for n in targets if re.search(r"(?:^| )" + folded(n) + r"(?:$| )", words)]
        if len(labels) != 1:
            return reply(("Tria " if ca else "Elige ") + ", ".join(targets))
        name = labels[0]
        area = folded(name)
        prefix = r"(?:(?:me puedes |puedes |pots |em pots ))?"
        join = r"(?:de la |de l |del |de |d |al |a la |en el |en la )?"
        if cover:
            cmd = re.fullmatch(prefix + r"(sube|puja|abre|obre|baja|baixa|cierra|tanca) la persiana "
                               + join + area, words)
            if cmd:
                up = cmd[1] in ("sube", "puja", "abre", "obre")
                verb = ("Pujar" if ca else "Subir") if up else ("Baixar" if ca else "Bajar")
                return self.propose(client, "cover", verb + " persiana " + name,
                                    dict(name=name, target="open" if up else "close"), ca, device)
            state = home.cover(name, deadline)
            labels = {"open": ("abierta", "oberta"), "closed": ("cerrada", "tancada"),
                      "opening": ("abriendo", "obrint"), "closing": ("cerrando", "tancant"),
                      "unknown": ("sin datos", "sense dades")}
            return reply(f"Persiana {name}, {labels[state][ca]}.")
        cmd = re.fullmatch(prefix + r"(?:pon|posa|ajusta) (?:el termostato?|la temperatura) "
                           + join + area + r" a ([a-z0-9]+)(?: grados| graus| c)?", words)
        if cmd:
            target = number(cmd[1])
            if not 18 <= target <= 26:
                return reply("Tria de 18 a 26 graus." if ca else "Elige entre 18 y 26 grados.")
            return self.propose(client, "climate", f"{name} a {target} C",
                                dict(name=name, target=target), ca, device)
        current, target = home.climate(name, deadline)
        if current is None:
            return reply("Sense dades de temperatura." if ca else "Sin datos de temperatura.")
        label = "Objectiu" if ca else "Objetivo"
        return reply(f"{name}, {current:g} °C." + (f" {label} {target:g} °C." if target is not None else ""))

    def ask(self, client, config, text, mask, memory, deadline, *, device=False):
        text = cleaned(text)
        words = folded(text)
        tokens = set(words.split())
        ca = bool(tokens & {"puja", "baixa", "obre", "tanca", "graus", "termostat", "encen", "pots", "llums", "llum", "rentadora", "rentar", "acabat", "quan",
                            "surti", "arribi", "avui", "dema", "correu", "correus", "recorda", "recordes",
                            "recordatoris", "vam", "oblida", "digues", "dient", "vull", "tinc", "esborrany"})
        now = self.state.now()
        if re.match(r"^(contesta|responde?|respon|redacta|borrador|esborrany)\b", words):
            match = re.search(r"(?:diciendo|dient|dile|digues(?:-li)?|borrador|esborrany|:)[ ,:]*(?:que )?(.+)$", text, re.I)
            if not match or len(match[1]) > 192:
                return reply("Què vols respondre?" if ca else "¿Qué quieres responder? Di «contesta diciendo…».")
            if device:
                return reply("Obre la resposta a Android." if ca else "Abre la respuesta en Android para dictar.")
            return self.propose(client, "draft", match[1], {}, ca, device)
        # Finishing is already monitored once per home. Never create an
        # arbitrary timer (or promise delivery on a sleeping phone).
        if re.fullmatch(r"(?:avisame|avisa m|notificame|dime) (?:cuando|quan) "
                        r"(?:(?:acabe|termine|finalice|acabi|s acabi) (?:la )?(?:lavadora|rentadora)|"
                        r"(?:la )?(?:lavadora|rentadora) (?:acabe|termine|finalice|acabi))"
                        r"(?: por favor| si us plau)?", words):
            if not self.state.home or not self.state.home.washer:
                return reply("Configura el sensor de la rentadora a Home Assistant." if ca else
                             "Configura el sensor de la lavadora en Home Assistant.")
            return reply("El final del cicle apareixerà als pendents. Activa els avisos a Mi Còdol." if ca else
                         "El fin de ciclo aparecerá en pendientes. Activa los avisos en Mi Còdol para recibirlo en el móvil.")
        remind = re.fullmatch(r"(?:recu[eé]rdame|av[ií]same|recorda[- ’']?m|avisa[- ’']?m) (.+)", text, re.I)
        if remind:
            result = when_data(remind[1], now, ca)
            if result is None:
                return reply("Quan t'aviso?" if ca else "¿Cuándo te aviso? Dime el plazo o el lugar.")
            return self.propose(client, "reminder", *result, ca, device)
        note = re.fullmatch(r"(?:recuerda|recorda|guarda|anota)(?: en (?:la )?memoria)?(?: que)? (.+)", text, re.I)
        if note:
            if device and not (mask and memory):
                return reply("Activa la memòria en mode personal." if ca else "Activa la memoria en modo personal.")
            body = note[1].strip(" .")
            if not body or len(body) > 88:
                raise Error(422)
            return self.propose(client, "memory", ("Desar " if ca else "Recordar ") + body,
                                dict(body=body), ca, device)
        forget = re.fullmatch(r"(?:olvida|oblida|borra|cancela|cancel la)(?: el)?(?: (recordatorio|recordatori))?(?: que)? (.+)", words)
        reminders = bool(tokens & {"recordatorios", "recordatoris"} or forget and forget[1])
        if forget or reminders or re.search(
                r"\b(que recuerdas|que recordes|mis recuerdos|mi memoria|meva memoria|mis notas|"
                r"que color me gusta|quin color m agrada|que me gusta|que m agrada)\b", words):
            if device and not (mask and (memory or reminders)):
                return reply("Activa la memoria en modo personal para consultar tus notas.")
            rows = self.state.notes(reminders)
            if forget:
                rows = [r for r in rows if forget[2] == folded(r[1])]
                if len(rows) != 1:
                    return reply("Indica el text exacte." if ca else "Indica el texto exacto de una sola nota.")
                ident, body = rows[0][:2]
                key, kind = ("cancel", "reminder") if reminders else ("forget", "memory")
                return self.propose(client, kind, ("Esborrar " if ca else "Borrar ") + body,
                                    {key: ident, "body": body}, ca, device)
            topic = re.search(r"(?:recuerdas|recordes) (?:sobre|de) (.+)", words)
            if topic and topic[1] not in ("mi", "mi mismo"):
                rows = [r for r in rows if topic[1] in folded(r[1])]
            elif re.search("me gusta|m agrada", words):
                rows = [r for r in rows if re.search("me gusta|m agrada", folded(r[1]))]
            return reply(". ".join(row[1] for row in rows[:4]) or ("Llista buida." if ca else "Lista vacía."))
        if tokens & {"persiana", "termostato", "termostat"} or "temperatura" in tokens and self.state.home and any(
                folded(name) in words for name in self.state.home.climates):
            return self.comfort(client, words, ca, deadline, device)
        if tokens & {"lavadora", "rentadora"}:
            status = self.state.sample(deadline)
            messages = {"running": ("La lavadora está en marcha.", "La rentadora està en marxa."),
                        "finished": ("La lavadora ha terminado.", "La rentadora ha acabat."),
                        "idle": ("La lavadora está en reposo.", "La rentadora està aturada."),
                        "unknown": ("No veo el estado de la lavadora.", "No veig l'estat de la rentadora.")}
            watts = "" if status["power"] is None else f' {status["power"]:g} W.'
            return reply(messages[status["phase"]][ca] + watts)
        if tokens & {"luz", "luces", "llum", "llums"}:
            return self.light(client, words, ca, deadline, device)
        if re.search(r"\b(hablamos|dije|te dije|vam parlar|vaig dir|hemos hablado|busca en (?:la )?memoria|empremta sobre)\b", words):
            source = "memory"
            if not memory or not self.allow_recall or device and not mask:
                return reply("Activa la memòria d'Empremta." if ca else "Activa la memoria de Empremta.")
        elif tokens & {"correo", "correos", "mail", "mails", "email", "emails", "correu", "correus"}:
            source = "email"
        elif tokens & {"agenda", "calendario", "calendari", "cita", "citas", "reunion", "reuniones", "reunio", "reunions"} or re.search(r"\bque (tengo|tinc)\b", words):
            source = "calendar"
        else:
            return None
        if (not config.empremta_token or source != "memory" and
                (source not in config.sources or not mask & {"calendar": 1, "email": 2}[source])):
            return reply("Cal donar permís a Empremta." if ca else "Falta permiso para consultar Empremta.")
        return personal(config, source, words, ca, now, deadline)

    def request(self, path, client, config, obj):
        deadline = time.monotonic() + min(config.timeout, 8)
        if path == "/v3/assistant":
            fields(obj, ("text",), ("personal", "memory"))
            mask, memory = obj.get("personal", 0), obj.get("memory", False)
            if type(mask) is not int or mask not in range(4) or type(memory) is not bool:
                raise Error(400)
            return self.ask(client, config, obj["text"], mask, memory, deadline) or reply(
                "Prueba con las luces, la lavadora, tu agenda, correo, recuerdos o recordatorios.")
        if path == "/v3/home":
            fields(obj)
            return self.snapshot(deadline)
        if path in ("/v3/confirm", "/v3/device"):
            fields(obj, ("id", "accept"))
            result = self.confirm(client, obj["id"], obj["accept"], path == "/v3/device")
            return short_text(result["text"]) if path == "/v3/device" else result
        if path == "/v3/events":
            fields(obj, optional=("personal", "notifications"))
            mask = obj.get("personal", 3)
            notifications = obj.get("notifications", False)
            if type(mask) is not int or mask not in range(4) or type(notifications) is not bool:
                raise Error(400)
            return self.state.feed(client, bool(mask), notifications)
        if path == "/v3/location":
            fields(obj, ("place", "inside"))
            if obj["place"] not in ("home", "work") or type(obj["inside"]) is not bool:
                raise Error(400)
            self.state.location(client, obj["place"], obj["inside"])
            return dict(ok=True)
        if path == "/v3/ack":
            fields(obj, ("id",))
            self.state.ack(valid_id(obj["id"]))
            return dict(ok=True)
        raise Error(404)
