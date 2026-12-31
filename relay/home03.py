"""Small Home Assistant client and sampled washer state machine for the relay."""
import http.client
import ipaddress
import json
import math
import re
import time
import unicodedata
import urllib.parse


class Unavailable(Exception):
    pass


def folded(text):
    return " ".join(re.findall(r"[a-z0-9]+", "".join(
        c for c in unicodedata.normalize("NFD", text.casefold()) if not unicodedata.combining(c))))


def local(host):
    if host == "localhost" or host.endswith(".local"):
        return True
    try:
        addr = ipaddress.ip_address(host)
    except ValueError:
        return False
    return addr.is_loopback or any(addr in ipaddress.ip_network(net) for net in
                                   ("10.0.0.0/8", "192.168.0.0/16", "172.16.0.0/12", "fc00::/7"))


class Home:
    """Only operator-configured targets. No URL, entity or service from a client or LLM."""
    def __init__(self, url, token, lights, washer, covers=None, climates=None):
        try:
            origin = urllib.parse.urlsplit(url)
            ok = (origin.hostname and origin.username is None and not origin.query
                  and not origin.fragment and origin.path in ("", "/")
                  and (origin.scheme == "https" or origin.scheme == "http" and local(origin.hostname))
                  and (origin.port is None or origin.port > 0))
        except ValueError:
            ok = False
        if not ok or not re.fullmatch(r"[!-~]{1,2048}", token):
            raise ValueError("Revisa CODOL_HA_URL y CODOL_HA_TOKEN")
        covers = {} if covers is None else covers
        climates = {} if climates is None else climates
        for domain, mapping in (("light", lights), ("cover", covers), ("climate", climates)):
            if (not isinstance(mapping, dict) or len(mapping) > 8
                    or any(not re.fullmatch(r"[a-zA-Z0-9À-ÖØ-öø-ÿ -]{1,24}", label) or not folded(label)
                           or not isinstance(entity, str)
                           or not re.fullmatch(domain+r"\.[a-z0-9_]{1,80}", entity)
                           for label, entity in mapping.items())
                    or len(set(map(folded, mapping))) != len(mapping)
                    or len(set(mapping.values())) != len(mapping)):
                raise ValueError(f"Revisa las entidades permitidas de {domain} en Home Assistant")
        if washer and not re.fullmatch(r"(?:binary_)?sensor\.[a-z0-9_]{1,80}", washer):
            raise ValueError("Revisa CODOL_HA_WASHER")
        self.origin, self.token = origin, token
        self.lights, self.washer = dict(lights), washer
        self.covers, self.climates = dict(covers), dict(climates)

    @classmethod
    def from_env(cls, env):
        if not any(env.get(k) for k in ("CODOL_HA_URL", "CODOL_HA_TOKEN", "CODOL_HA_LIGHTS",
                                       "CODOL_HA_WASHER", "CODOL_HA_COVERS", "CODOL_HA_CLIMATES")):
            return None
        try:
            lights, covers, climates = [json.loads(env.get("CODOL_HA_"+key, "{}"))
                                         for key in ("LIGHTS", "COVERS", "CLIMATES")]
        except (ValueError, RecursionError):
            raise ValueError("Las entidades de Home Assistant requieren objetos JSON") from None
        return cls(env.get("CODOL_HA_URL", ""), env.get("CODOL_HA_TOKEN", ""), lights,
                   env.get("CODOL_HA_WASHER", ""), covers, climates)

    def _request(self, path, deadline, body=None):
        left = deadline - time.monotonic()
        if left <= 0:
            raise Unavailable()
        connection = (http.client.HTTPSConnection if self.origin.scheme == "https"
                      else http.client.HTTPConnection)
        conn = connection(self.origin.hostname, self.origin.port, timeout=min(3, left))
        try:
            conn.request("GET" if body is None else "POST", "/api/" + path,
                         None if body is None else json.dumps(body).encode(),
                         {"Authorization": "Bearer " + self.token, "Content-Type": "application/json"})
            with conn.getresponse() as res:
                if res.status != 200 or res.getheader("Content-Type", "").split(";")[0] != "application/json":
                    raise Unavailable()
                buf = bytearray()
                while True:
                    left = deadline - time.monotonic()
                    if left <= 0:
                        raise Unavailable()
                    if conn.sock is not None:
                        conn.sock.settimeout(min(3, left))
                    chunk = res.read1(8192)
                    if not chunk:
                        break
                    buf.extend(chunk)
                    if len(buf) > 131072:
                        raise Unavailable()
                return json.loads(buf)
        except (http.client.HTTPException, OSError, ValueError, RecursionError):
            raise Unavailable() from None
        finally:
            conn.close()

    def _state(self, entity, deadline):
        obj = self._request("states/" + entity, deadline)
        if (not isinstance(obj, dict) or obj.get("entity_id") != entity
                or not isinstance(obj.get("state"), str)):
            raise Unavailable()
        return obj

    def light(self, label, deadline):
        try:
            state = self._state(self.lights[label], deadline)["state"]
        except Unavailable:
            return "unknown"
        return state if state in ("on", "off") else "unknown"

    def set_light(self, labels, state, deadline):
        if state not in ("on", "off") or not labels or any(label not in self.lights for label in labels):
            raise Unavailable()
        targets = [self.lights[label] for label in labels]
        result = self._request("services/light/turn_" + state, deadline, {"entity_id": targets})
        # The service response alone does not guarantee that the hardware changed state.
        if not isinstance(result, list):
            raise Unavailable()
        return all(self.light(label, deadline) == state for label in labels)

    def cover(self, name, deadline):
        try:
            item = self._state(self.covers[name], deadline)
        except Unavailable:
            return "unknown"
        attrs = item.get("attributes")
        if (not isinstance(attrs, dict) or attrs.get("device_class") not in {"blind", "shade", "shutter"}
                or item["state"] not in ("open", "closed", "opening", "closing")):
            return "unknown"
        return item["state"]

    def set_cover(self, name, target, deadline):
        if (name not in self.covers or target not in ("open", "close")
                or self.cover(name, deadline) == "unknown"):
            raise Unavailable()
        result = self._request("services/cover/" + target + "_cover", deadline, {"entity_id": self.covers[name]})
        expected = ("open", "opening") if target == "open" else ("closed", "closing")
        return isinstance(result, list) and self.cover(name, deadline) in expected

    def _thermostat(self, name, deadline):
        # Home Assistant uses its configured temperature unit. Never assume Celsius.
        config = self._request("config", deadline)
        if (not isinstance(config, dict) or not isinstance(config.get("unit_system"), dict)
                or config["unit_system"].get("temperature") != "°C"):
            raise Unavailable()
        item = self._state(self.climates[name], deadline)
        if item["state"] in ("unknown", "unavailable") or not isinstance(item.get("attributes"), dict):
            raise Unavailable()
        return item["attributes"]

    @staticmethod
    def _temp(attrs, key):
        value = attrs.get(key)
        if type(value) in (float, int) and -60 <= value <= 100:
            return value
        return None

    def climate(self, name, deadline):
        try:
            attrs = self._thermostat(name, deadline)
            return self._temp(attrs, "current_temperature"), self._temp(attrs, "temperature")
        except Unavailable:
            return None, None

    def set_temperature(self, name, target, deadline):
        if name not in self.climates or type(target) is not int or not 18 <= target <= 26:
            raise Unavailable()
        attrs = self._thermostat(name, deadline)
        low, high = self._temp(attrs, "min_temp"), self._temp(attrs, "max_temp")
        if (low is None or high is None or not low <= target <= high
                or self._temp(attrs, "temperature") is None):
            raise Unavailable()
        result = self._request("services/climate/set_temperature", deadline,
                               {"entity_id": self.climates[name], "temperature": target})
        return isinstance(result, list) and self.climate(name, deadline)[1] == target

    def sample(self, deadline):
        if not self.washer:
            return "unknown", None
        try:
            obj = self._state(self.washer, deadline)
        except Unavailable:
            return "unknown", None
        value = obj["state"].strip().casefold()
        attrs = obj.get("attributes")
        unit = attrs.get("unit_of_measurement") if isinstance(attrs, dict) else None
        if unit in ("W", "kW"):
            try:
                watts = float(value) * (1000 if unit == "kW" else 1)
            except ValueError:
                return "unknown", None
            if math.isfinite(watts) and 0 <= watts <= 10000:
                return "power", round(watts, 2)
        elif not unit:
            if value in ("on", "run", "running", "washing", "rinsing", "spinning", "lavando", "rentant"):
                return "running", None
            if value in ("off", "idle", "standby"):
                return "idle", None
            if value in ("done", "complete", "completed", "finished", "end", "finalizado", "acabat"):
                return "finished", None
        return "unknown", None


def advance(prev, sample, now):
    """Return persistent state and a completion edge. Never infer a finish on data loss."""
    mode, watts = sample
    active = prev.get("active", False)
    last = prev.get("last", now)
    phase = prev.get("phase", "idle")
    # Require fresh evidence after a restart, stale sample or an unknown value.
    if mode == "unknown" or not 0 <= now - last <= 75:
        active, prev, phase = False, {}, "idle"
    since = prev.get("since", now)
    candidate = ""
    if mode == "power":
        if active and watts <= 3:
            candidate = "low"
        elif not active and watts >= 10:
            candidate = "high"
    elif mode == "idle" and active:
        candidate = "low"
    if candidate != prev.get("candidate") or not candidate:
        since = now
    done = active and (mode == "finished" or candidate == "low" and now - since >= 180)
    if mode == "running" or candidate == "high" and now - since >= 120:
        phase, active = "running", True
    elif mode == "finished" or done:
        phase, active = "finished", False
    elif mode == "unknown":
        phase = "unknown"
    elif not active and phase != "finished":
        phase = "idle"
    return (dict(last=now, phase=phase, active=active, since=since,
                 candidate=candidate, power=watts), done)
