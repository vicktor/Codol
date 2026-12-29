"""Offline Empremta contract tests. Mocked HTTPS, synthetic records only."""
import contextlib
import io
import json
import ssl
import time
import unittest
from unittest.mock import patch

import empremta as e

TOKEN = "emps_" + "X" * 43
DAY = "2026-12-29"
WHEN = DAY + " 12:15"


def summary(ident="one", kind="email", stamp=WHEN, **fields):
    return {"itemId": ident, "kind": kind, "date": stamp, "title": "Cita", **fields}


def message(ident="one", **fields):
    return {**summary(ident), "title": "Cita", "author": "Alex", "text": "Aviso", **fields}


def envelope(data, number=1, **fields):
    return {"jsonrpc": "2.0", "id": number, "result": {
        "isError": False, "content": [{"type": "text", "text": json.dumps(data)}]}, **fields}


class Response(io.BytesIO):
    def __init__(self, value, status=200, mime="application/json; charset=utf-8", length=None):
        data = value if isinstance(value, bytes) else json.dumps(value).encode()
        super().__init__(data)
        self.status = status
        self.headers = {"Content-Type": mime, "Content-Length": length}

    def getheader(self, name, default=None):
        return self.headers.get(name, default)


class EmpremtaTests(unittest.TestCase):
    def setUp(self):
        for name in ("socket.socket", "socket.getaddrinfo"):
            guard = patch(name, side_effect=AssertionError("Unexpected network access"))
            guard.start()
            self.addCleanup(guard.stop)
        stub = patch("empremta.http.client.HTTPSConnection")
        self.addCleanup(stub.stop)
        self.https = stub.start()
        self.conn = self.https.return_value
        self.conn.sock = None

    def lookup(self, *answers, **opts):
        self.conn.getresponse.side_effect = [
            obj if isinstance(obj, (Response, Exception)) else Response(envelope(obj, i))
            for i, obj in enumerate(answers, 1)]
        args = dict(source="email", start=DAY, end=DAY, deadline=time.monotonic() + 8)
        return e.lookup(e.DEFAULT_URL, TOKEN, **{**args, **opts})

    def test_validate(self):
        e.validate(e.DEFAULT_URL, TOKEN)
        for url in (e.DEFAULT_URL + "/", e.DEFAULT_URL + "?a=1", e.DEFAULT_URL.replace("https", "http"),
                    "https://empremta.bauber.xyz@wrong.invalid/mcp", "https://other.invalid/mcp", ""):
            with self.assertRaises(ValueError):
                e.validate(url, TOKEN)
        for key in ("emp_" + "X"*43, TOKEN[:-1], TOKEN+"a", TOKEN+"\r\n", None):
            with self.assertRaises(ValueError):
                e.validate(e.DEFAULT_URL, key)
        for opts in (dict(source="note"), dict(source=[]), dict(start="2026-12-22"),
                     dict(end="2026-12-26"), dict(start="2026-02-29"), dict(query="x"*81),
                     dict(query="first\nsecond"), dict(query="\x00"), dict(query=4),
                     dict(query="!!!"), dict(deadline=float("nan"))):
            with self.assertRaises(ValueError):
                self.lookup(**opts)
        self.https.assert_not_called()

    def test_stateless_personal_mcp_and_minimization(self):
        result = self.lookup(
            {"conversations": [{"summary": "UNRELATED"}], "episodes": ["UNRELATED"],
             "items": [summary("note", "note"), summary("evt", "event"),
                       summary("out", stamp="2026-12-30 01:00"), summary()]},
            message(title="Prueba", participants=["UNRELATED"], version=2, text="Aviso\n" + TOKEN),
        )
        self.assertEqual(result, {"source": "email", "incomplete": False, "items": [
            {"title":"Prueba", "author":"Alex", "date": WHEN, "text":"Aviso [oculto]"}]})
        host = self.https.call_args
        self.assertEqual(host.args[0], "empremta.bauber.xyz")
        self.assertTrue(host.kwargs["context"].check_hostname)
        self.assertEqual(host.kwargs["context"].verify_mode, ssl.CERT_REQUIRED)
        self.assertEqual(self.conn.request.call_count, 2)
        expected = [("review_period", {"from": DAY, "to": DAY}), ("read_item", {"itemId": "one"})]
        for i, req in enumerate(self.conn.request.call_args_list, 1):
            method, path, body, headers = req.args
            self.assertEqual((method, path), ("POST", "/mcp"))
            self.assertEqual(headers["Authorization"], "Bearer " + TOKEN)
            self.assertEqual(headers["Accept"], "application/json, text/event-stream")
            self.assertNotIn("X-Empremta-Subject", headers)
            name, args = expected[i-1]
            self.assertEqual(json.loads(body), {"jsonrpc":"2.0", "method":"tools/call", "id": i,
                                                "params":{"name":name, "arguments":args}})
        self.conn.close.assert_called_once()

    def test_calendar_local_start_not_creation(self):
        items = [summary("a","event"), summary("b","event"), summary("mail"),
                 summary("c","event",status="cancelled"), summary("d","event",status="declined")]
        result = self.lookup({"items":items},
            message("a", kind="event", date="2026-10-10 11:15", starts=WHEN, ends=DAY + " 13:15",
                    title="Reunión", author="Alex", text="Lugar: BCN"),
            message("b",kind="event",starts="2026-12-31 13:15"), source="calendar",
            query="reunion bcn")
        self.assertEqual(result["items"], [dict(title="Reunión",author="Alex",date=WHEN,
                                                ends=DAY+" 13:15",text="Lugar: BCN")])
        self.assertTrue(result["incomplete"])

    def test_no_hits_are_distinct_from_incomplete(self):
        self.assertEqual(self.lookup({"items":[]}), {"source":"email","items":[],"incomplete":False})
        cut = {"items":[],"omitted":{"items":{"shownUntil":DAY,"more":"2+"},"next":"ignore me"}}
        self.assertEqual(self.lookup(cut), {"source":"email","items":[],"incomplete":True})
        self.assertTrue(self.lookup({"items":[], "truncated":True})["incomplete"])
        self.assertTrue(self.lookup({"items":[summary()]}, message(next=180), query="ausente")["incomplete"])
        self.assertEqual(self.lookup({"items":[summary()]},message(),query="ausente")["incomplete"],False)

    def test_clipped_pages_overlap_and_ids_are_deduplicated(self):
        first = {"items":[summary()],"omitted":{"items":{"shownUntil":DAY},"next": "ignore me"}}
        second = {"items":[summary(),summary("two")]}
        result = self.lookup(first, second, message(), message("two", title="Nueva"), start="2026-12-23")
        self.assertFalse(result["incomplete"])
        self.assertEqual([x["title"] for x in result["items"]], ["Cita","Nueva"])
        self.assertEqual(self.conn.request.call_count,4)
        args = json.loads(self.conn.request.call_args_list[1].args[2])["params"]["arguments"]
        self.assertEqual(args, {"from":DAY, "to":DAY})

    def test_unrelated_or_superseded_detail(self):
        for bad in [message(kind="ticket"),message(newerVersion="new"),message(status="deleted"),
                    message(date="2026-12-28 23:59"), message(group="group")]:
            result = self.lookup({"items":[summary()]},bad)
            self.assertFalse(result["items"])
            self.assertTrue(result["incomplete"])

    def test_record_budget_filter_and_order(self):
        rows = [summary(str(i),stamp=DAY+f" 0{i}:15") for i in range(8)]
        answers = [message(str(i),date=DAY+f" 0{i}:15",author="x"*220,title="y"*300,text="z"*600)
                   for i in range(7,-1,-1)]
        result = self.lookup({"items":rows}, *answers)
        self.assertEqual([row["date"] for row in result["items"]], [i["date"] for i in answers[:4]])
        self.assertTrue(result["incomplete"])
        self.assertEqual(self.conn.request.call_count,5)
        self.assertEqual([len(result["items"][0][k]) for k in ("title","author","text")],[120,96,180])
        self.conn.reset_mock()
        result = self.lookup({"items":rows}, *answers,query="ausente")
        self.assertEqual(result["items"],[])
        self.assertTrue(result["incomplete"])
        self.assertEqual(self.conn.request.call_count,7)

    def test_fail_closed_and_redacted(self):
        records = [Response(b"redirect",302),Response({},403),Response({},429),Response(b"x",500),
                   Response({},mime="text/event-stream"),Response(b"x"*131073),
                   Response(envelope({"items":[]}),length="1024"),Response(b"not-json"),
                   Response(envelope({},number=27)),Response(envelope({},result={"isError":True})),
                   Response(envelope({},error={"code": 401, "message":TOKEN})),
                   Response(envelope({"error":TOKEN})), {"bad":[]}, {"items":{}},
                   {"items":[{"kind":"email"}]}, {"items":[summary(stamp="2026-12-29 24:00")]},
                   TimeoutError(TOKEN), ssl.SSLError(TOKEN)]
        output = io.StringIO()
        with contextlib.redirect_stderr(output), contextlib.redirect_stdout(output):
            for record in records:
                self.conn.reset_mock()
                with self.assertRaises(e.Unavailable) as error:
                    self.lookup(record)
                self.assertNotIn(TOKEN,str(error.exception))
                self.assertEqual(self.conn.request.call_count,1)
                self.conn.close.assert_called_once()
            with self.assertRaises(e.Unavailable):
                self.lookup({"items":[summary()]},message("DIFFERENT"))
        self.assertEqual(output.getvalue(),"")

    def test_latest_date_still_checked_when_week_overflows(self):
        def full(day):
            return {"items":[], "omitted":{"items":{"shownUntil":day, "more":"1+"}}}
        result = self.lookup(full("2026-12-23"), full("2026-12-24"),
                             {"items":[summary()]}, message(), start="2026-12-23")
        self.assertTrue(result["incomplete"])
        self.assertEqual(len(result["items"]),1)
        args = json.loads(self.conn.request.call_args_list[2].args[2])["params"]["arguments"]
        self.assertEqual(args, {"from":DAY, "to":DAY})

    def test_only_send_short_relevant_extract(self):
        body = "Introducción " * 70 + "Reunión en Madrid · https://private.invalid PIN 123456"
        data = self.lookup({"items":[summary()]}, message(text=body), query="reunion")
        excerpt = data["items"][0]["text"]
        self.assertIn("Reunión", excerpt)
        self.assertLessEqual(len(excerpt),180)
        self.assertNotIn("private.invalid",excerpt)
        self.assertNotIn("123456",excerpt)

    def test_expired_deadline(self):
        with self.assertRaises(e.Unavailable):
            self.lookup(deadline=time.monotonic()-1)
        self.https.assert_not_called()


if __name__ == "__main__":
    unittest.main()
