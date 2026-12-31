from concurrent.futures import ThreadPoolExecutor
from email.message import Message
import io
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from urllib.parse import parse_qs, urlsplit

import fleet03 as f


class Handler:
    def __init__(self, path, body=b"{}", token=None, method="POST"):
        self.path, self.command = path, method
        self.headers = Message()
        self.headers["Content-Type"]="application/json"
        self.headers["Content-Length"]=str(len(body))
        if token:
            self.headers["Authorization"]="Bearer "+token
        self.rfile, self.wfile = io.BytesIO(body), io.BytesIO()
        self.response = {}

    def send_response_only(self, status):
        self.status = status

    def send_header(self, key, value):
        self.response[key] = value

    def end_headers(self):
        pass


class Fleet(unittest.TestCase):
    master = "testing-"+44*"a"

    def setUp(self):
        root = tempfile.TemporaryDirectory()
        self.addCleanup(root.cleanup)
        self.folder = Path(root.name)
        env = patch.dict(os.environ, CODOL_STATE_DIR=root.name,
                         CODOL_PUBLIC_URL="https://test.invalid/codol", CODOL_WEB_INSTALL="1")
        env.start()
        self.addCleanup(env.stop)

    def call(self, endpoint, data=None, token=None):
        return f.perform("/v3/"+endpoint, data or {}, token or self.master, self.master)

    def enroll(self):
        return self.call("pair",dict(name="Pixel",code=self.call("pair-code")["code"]))

    def test_scoped_pairing(self):
        a,b = self.enroll(), self.enroll()
        for d in (a,b):
            self.assertTrue(f.authorize(d["token"], self.master))
            self.assertNotIn(d["token"].encode(),(self.folder/"devices.sqlite3").read_bytes())
        self.assertEqual(self.call("account",token=a["token"])["id"],a["id"])
        with self.assertRaises(f.Problem):
            self.call("pair-code",token=a["token"])
        with self.assertRaises(f.Problem):
            self.call("device-revoke",{"id":b["id"]},a["token"])
        self.call("device-revoke",{"id":a["id"]},a["token"])
        self.assertFalse(f.authorize(a["token"],self.master))
        self.assertTrue(f.authorize(b["token"],self.master))
        self.assertEqual([p["id"] for p in self.call("catalog")["personas"]],
                         ["pelusa","brisa","xispa","savi"])
        self.assertEqual(f.personality("invented"),"")

    def test_expiry_and_race(self):
        issue = self.call("pair-code")
        self.assertEqual(parse_qs(urlsplit(issue["uri"]).query),
                         {"server":["https://test.invalid/codol"],"code":[issue["code"]]})
        def claim(_):
            try:
                self.call("pair",{"code":issue["code"],"name":"test"})
                return True
            except f.Problem:
                return False
        with ThreadPoolExecutor(max_workers=5) as pool:
            self.assertEqual(sum(pool.map(claim,range(5))),1)
        issue = self.call("pair-code")
        with patch("time.time",return_value=issue["expires"]):
            self.assertFalse(claim(0))
        with patch.dict(os.environ,CODOL_PUBLIC_URL="http://test.invalid"):
            with self.assertRaises(f.Problem):
                self.call("pair-code")

    def test_suspended_and_legacy(self):
        client=self.enroll()
        with f.database() as db:
            db.execute("UPDATE plan SET expires=1")
        self.assertFalse(f.authorize(client["token"],self.master))
        self.assertFalse(self.call("account",token=client["token"])["active"])
        with self.assertRaises(f.Problem):
            self.call("catalog",token=client["token"])
        with patch.dict(os.environ,CODOL_STATE_DIR=""):
            self.assertTrue(f.authorize(self.master,self.master))
            self.assertFalse(f.authorize(client["token"],self.master))
            self.assertFalse(f.authorize("",""))

    def test_http_and_web_whitelist(self):
        for path,method,status in (("/v3/account","POST",200),("/install/","GET",200),
                                   ("/install/../server.py","GET",404),("/install/build/secret.pem","GET",404),
                                   ("/v3/pair-code","GET",405)):
            h=Handler(path,token=self.master,method=method)
            self.assertTrue(f.dispatch(h,self.master))
            self.assertEqual(h.status,status)
            self.assertTrue(h.close_connection)
            self.assertEqual(h.response["Cache-Control"],"no-store")
            self.assertNotIn(self.master.encode(),h.wfile.getvalue())
        h=Handler("/v3/account")
        f.dispatch(h,self.master)
        self.assertEqual(h.status,401)
        h=Handler("/v3/pair-code",token=self.master)
        h.headers["Authorization"]="Bearer "+self.master
        f.dispatch(h,self.master)
        self.assertEqual(h.status,400)
        self.assertFalse(f.dispatch(Handler("/voice"),self.master))
        h=Handler("/v3/pair-code",token=self.master)
        f.dispatch(h,self.master)
        self.assertEqual(len(json.loads(h.wfile.getvalue())["code"]),32)


if __name__ == "__main__":
    unittest.main()
