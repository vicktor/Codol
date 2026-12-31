"""OS 0.2 protocol invariants. Only synthetic requests, clocks and upstream fixtures."""
import dataclasses
import datetime as dt
import json
import unittest
from unittest.mock import patch

import server as s
import test_server as voice
import test_voice as api
import test_empremta as mcp
import test_summary as summary


def reply(text="Esta tarde lloverá."):
    data = json.loads(voice.api_response())
    data["choices"][0]["message"]["audio"]["transcript"] = text
    return mcp.Response(data)


def transcript(text):
    return mcp.Response({"choices":[{"finish_reason":"stop","message":{"content":text}}]})


class DeviceProtocol(unittest.TestCase):
    http = voice.RelayTests.http

    def setUp(self):
        voice.RelayTests.setUp(self)
        self.app.alternate = None
        self.app.dialogues = s.Dialogues()

    def post(self, path="/voice", settings="0,0,0,0", context=None, **extra):
        headers = dict(X_Codol_OS="2",X_Codol_Options=settings,Content_Type=s.PCM_V2)
        if path == "/summary":
            headers["body"] = b""
        if context is not None:
            headers["X_Codol_Context"] = context
        headers.update(extra)
        return self.http(path=path, **headers)

    def test_strict_version_framing_and_permissions(self):
        for k, expected in [
            (dict(Content_Type=s.MIME), 415), (dict(X_Codol_OS="1"),400),
            (dict(extra=("X-Codol-Options: 0,0,0,0",)),400),
            (dict(extra=("X-Codol-OS: 2",)),400),
            (dict(settings="0,1,1,0"),400), (dict(settings="1,11,0,0"),400),
            (dict(settings="2,1,0,0"),403), (dict(settings="0,0,0,1"),403),
            (dict(settings="0,0,0,4"),400), (dict(context="123"),400),
            (dict(context="g"*32),400), (dict(path="/summary"),403),
            (dict(path="/dictate",context="a"*32),400),
            (dict(path="/dictate",settings="0,0,0,1"),403),
        ]:
            with self.subTest(k=k):
                self.assertEqual(self.post(**k)[0],expected)
        self.assertEqual(self.http(path="/dictate")[0],400)
        self.upstream.assert_not_called()

    def test_independent_contexts_voices_styles_and_goodbye(self):
        x,y="1"*32,"2"*32
        self.conn.getresponse.side_effect = [
            reply(),reply(),reply(),reply(),reply(),reply(),reply(),reply("Fins aviat!"),reply()]
        for n,(identifier,style,expected) in enumerate([
            (x,1,2), (y,1,2), (x,1,4), (x,1,6), (x,1,8), (x,1,8),
            (x,2,2), (x,1,8), (x,1,2)
        ]):
            result,head,_ = self.post(settings=f"1,5,{style},0",context=identifier)
            self.assertEqual(result,200)
            self.assertIn(b"X-Codol-OS: 2",head)
            self.assertEqual(b"X-Codol-End: 1" in head,n==7)
            payload = json.loads(self.conn.request.call_args.args[2])
            self.assertNotIn(identifier,str(payload))
            self.assertNotIn("tools",payload)
            self.assertIn(s.STYLES[style],str(payload))
            self.assertEqual(payload["audio"]["voice"],"coral")
            self.assertEqual(len(payload["messages"]),expected)
        self.assertLessEqual(len(self.app.dialogues.saved), 8)

    def test_expiry_eviction_collision_and_exception_cleanup(self):
        store = self.app.dialogues
        with patch("server.time.monotonic",return_value=10.0) as clock:
            with store.active("same") as pending:
                pending.append(["user","reply"])
                with self.assertRaises(s.RelayError) as err:
                    with store.active("same"):
                        self.fail()
                self.assertEqual(err.exception.status,409)
            for i in range(10):
                with store.active(i) as turns:
                    turns.append([i])
            self.assertEqual(list(store.saved),list(range(2,10)))
            with self.assertRaises(TimeoutError):
                with store.active(9):
                    raise TimeoutError
            self.assertNotIn(9,store.saved)
            self.assertFalse(store.pending)
            clock.return_value=70.0
            store.expire()
            self.assertFalse(store.saved)

    def test_empremta_only_for_selected_sources_and_never_personal_context(self):
        self.app.config = dataclasses.replace(voice.CONFIG,empremta_token=mcp.TOKEN,
                                              sources=frozenset({"calendar"}))
        self.conn.getresponse.side_effect = [reply(),api.openai(api.call("email"))]
        self.assertEqual(self.post(context="c"*32)[0],200)
        self.assertNotIn("tools",json.loads(self.conn.request.call_args.args[2]))
        self.assertEqual(self.post(settings="0,0,0,2")[0],403)
        self.assertEqual(self.post(settings="0,0,0,1",context="d"*32)[0],400)
        self.assertEqual(self.post(settings="0,0,0,1")[0],403)
        request=json.loads(self.conn.request.call_args.args[2])
        source=request["tools"][0]["function"]["parameters"]["properties"]["source"]
        self.assertEqual(source["enum"],["calendar"])
        self.assertEqual(self.conn.request.call_count,2)
        self.assertEqual(self.conn.request.call_args.args[1],"/v1/chat/completions")
        self.assertEqual(len(self.app.dialogues.saved),1)

    def test_masked_digest_and_missing_sources(self):
        self.app.config=dataclasses.replace(voice.CONFIG,empremta_token=mcp.TOKEN)
        now=dt.datetime.fromisoformat(mcp.DAY+"T13:00:00+01:00")
        def day():
            return summary.page(summary.item("item1","event","15:00"),
                                summary.item("item2","email","10:30"))
        self.conn.getresponse.side_effect=[day(),reply(),day(),reply()]
        with patch("server.dt.datetime") as clock:
            clock.now.return_value=now
            for mask,header,hidden in ((1,"01,00,1500,0","correo"),(2,"00,01,----,0","cita")):
                status,head,_=self.post("/summary",settings=f"0,0,0,{mask}")
                self.assertEqual(status,200)
                self.assertIn(header.encode(),head)
                text=json.loads(self.conn.request.call_args.args[2])["messages"][-1]["content"]
                self.assertNotIn(hidden,text)
        self.assertFalse(self.app.dialogues.saved)

    def test_legacy_transport_can_be_disabled(self):
        values=dict(CODOL_TOKEN=voice.TOKEN, OPENAI_API_KEY="openai-test", CODOL_REQUIRE_V2="1")
        self.app.config=s.Config.from_env(values)
        self.assertEqual(self.http()[0],415)
        self.upstream.assert_not_called()
        self.assertEqual(self.post()[0],200)

    def test_explicit_alternate_provider(self):
        values=dict(CODOL_TOKEN=voice.TOKEN,OPENAI_API_KEY="openai-test",GEMINI_API_KEY="gemini-test")
        primary=s.Config.from_env(values)
        self.assertIsNone(s.alternate_config(primary,values))
        with self.assertRaises(ValueError):
            s.alternate_config(primary,dict(CODOL_ALLOW_PROVIDER_SWITCH="1"))
        with self.assertRaises(ValueError):
            s.Config.from_env(dict(values,CODOL_EMPREMTA_SOURCES="email,drive"))
        self.app.alternate=s.alternate_config(primary,dict(values,CODOL_ALLOW_PROVIDER_SWITCH="1"))
        self.conn.getresponse.side_effect=[api.output(),api.output("audio")]
        self.assertEqual(self.post(settings="2,30,3,0")[0],200)
        _,path,data,headers=self.conn.request.call_args.args
        self.assertEqual(path,"/v1beta/interactions")
        self.assertEqual(headers["x-goog-api-key"],"gemini-test")
        self.assertNotIn("openai-test",str(self.conn.request.call_args_list))
        self.assertIn(s.CATALOG["gemini"][-1],data.decode())

    def test_dictation_ascii_no_tools_no_retained_audio(self):
        self.app.config=dataclasses.replace(voice.CONFIG,empremta_token=mcp.TOKEN)
        self.conn.getresponse.side_effect=[
            transcript("¿Cómo estás?"),transcript(""),transcript("ñ"*193),
            transcript("😀"),api.openai(api.call()),api.output()]
        status,head,text=self.post("/dictate")
        self.assertEqual((status,text),(200,b"Como estas?"))
        self.assertIn(s.TEXT_V2.encode(),head)
        request=json.loads(self.conn.request.call_args.args[2])
        self.assertNotIn("tools",request)
        self.assertFalse(request["store"])
        self.assertEqual(request["modalities"],["text"])
        for expected in [422,422,422,502]:
            self.assertEqual(self.post("/dictate")[0],expected)
        self.app.config=s.Config(voice.TOKEN,"gemini-test",provider="gemini",model=s.GEMINI_MODEL)
        status,_,text=self.post("/dictate")
        self.assertEqual((status,text),(200,b"Tienes una cita a mediodia."))
        self.assertEqual(self.conn.request.call_count,6)
        self.assertFalse(self.app.dialogues.saved)


if __name__ == "__main__":
    unittest.main()
