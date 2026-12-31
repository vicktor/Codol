"""Offline v3 HTTP contract, typed approvals, fixtures for REST and Empremta MCP."""
import concurrent.futures
import dataclasses
import datetime as dt
import json
import os
import re
import tempfile
import time
import unittest
from unittest.mock import patch

import assistant03 as a
import home03 as h
import server
import test_empremta as mcp
import test_os02 as os02
import test_server as voice
import test_voice as api

ENV = dict(CODOL_HA_URL="https://ha.example.invalid:8123",
           CODOL_HA_TOKEN="ha-test-only", CODOL_HA_LIGHTS='{"salón":"light.one","cocina":"light.two"}',
           CODOL_HA_WASHER="sensor.washer", CODOL_HA_COVERS='{"salón":"cover.blind"}',
           CODOL_HA_CLIMATES='{"salón":"climate.one"}', CODOL_EMPREMTA_MEMORY="1")
NOW = int(dt.datetime(2026, 12, 29, 10, 0, tzinfo=a.MADRID).timestamp())


class AssistantHTTP(unittest.TestCase):
    http = voice.RelayTests.http
    post = os02.DeviceProtocol.post

    def setUp(self):
        os02.DeviceProtocol.setUp(self)
        self.folder = self.enterContext(tempfile.TemporaryDirectory())
        self.now = NOW
        self.app.api_quota = server.Quota(100)
        self.app.config = dataclasses.replace(self.app.config, empremta_token=mcp.TOKEN)
        self.restart()

    def restart(self):
        self.app.assistant = a.Assistant.from_env(dict(ENV, CODOL_STATE_DIR=self.folder))
        self.state = self.app.assistant.state
        self.state.clock = lambda: self.now

    def rpc(self, path, status=200, data=None, **options):
        body = json.dumps(data or {}).encode()
        code, head, result = self.http(body, path="/v3/"+path, Content_Type="application/json", **options)
        self.assertEqual(code, status)
        if code != 200:
            return
        if path == "device":
            self.assertIn(b"text/plain; charset=us-ascii", head)
            self.assertRegex(result, rb"^[A-Z0-9 .,:?!/@+%*-]{1,108}$")
            return result
        self.assertIn(b"application/json", head)
        return json.loads(result)

    def ask(self, text, **opts):
        return self.rpc("assistant", data=dict(text=text, **opts))

    def confirm(self, action, accept=True, status=200, path="confirm"):
        return self.rpc(path, status, dict(id=action["id"], accept=accept))

    def test_real_paired_tokens_persona_history_and_revocation(self):
        with patch.dict(os.environ, CODOL_STATE_DIR=self.folder, CODOL_PUBLIC_URL="https://test.invalid"):
            code = self.rpc("pair-code")["code"]
            account = self.rpc("pair", data={"code":code,"name":"Android"}, Authorization=None)
            bearer = "Bearer " + account["token"]
            self.assertEqual(self.http(Authorization=bearer)[0],415)
            pending = self.rpc("assistant", data={"text":"Enciende la luz del salón"},
                               Authorization=bearer)["action"]
            self.assertFalse(self.rpc("events")["actions"])
            self.confirm(pending,status=410)
            self.assertEqual(self.rpc("events",Authorization=bearer)["actions"],[pending])
            self.conn.getresponse.side_effect = [os02.reply(),os02.reply(),os02.reply()]
            for auth in (bearer, "Bearer "+voice.TOKEN, bearer):
                status,_,_=self.post(context="b"*32, X_Codol_Persona="brisa",Authorization=auth)
                self.assertEqual(status,200)
            requests=[json.loads(c.args[2])["messages"] for c in self.conn.request.call_args_list]
            self.assertEqual(list(map(len,requests)),[2,2,4])
            self.assertIn(server.fleet03.personality("brisa"),str(requests[0][-1]))
            self.rpc("device-revoke",data={"id":account["id"]})
            self.rpc("events",401,Authorization=bearer)

    def test_home_snapshot_matches_android_fields(self):
        state=lambda entity, value, **attrs: mcp.Response({"entity_id":entity,"state":value,"attributes":attrs})
        self.conn.getresponse.side_effect=[
            state("sensor.washer","0.125",unit_of_measurement="kW"),
            state("light.one","on"),state("light.two","off"),
            state("cover.blind","closed",device_class="blind"),
            mcp.Response({"unit_system":{"temperature":"°C"}}),
            state("climate.one","heat",current_temperature=19.5,temperature=20)]
        result = self.rpc("home")
        self.assertEqual(result["power"],125)
        self.assertEqual(result["washer"],"idle")
        self.assertEqual(result["lights"],[dict(name="salón",state="on"),dict(name="cocina",state="off")])
        self.assertEqual(result["covers"],[dict(name="salón",state="closed")])
        self.assertEqual(result["climates"],[dict(name="salón",current=19.5,target=20)])

    def test_strict_http_and_consent(self):
        self.rpc("assistant", 401, {"text":"hola"}, Authorization="Bearer bad")
        for path, obj in (("assistant", {"text":"hola", "personal":True}),
                          ("assistant", {"text":"hola", "memory":1}),
                          ("assistant", {"text":"hola", "service":"light.turn_on"}),
                          ("events", {"personal":"0"}), ("location", {"inside":True,"place":"unknown"}),
                          ("location", {"inside":0, "place":"work"}), ("home", {"token":0}),
                          ("confirm", {"accept":1, "id":"a"*32})):
            self.rpc(path, 400, obj)
        for data, status in ((b'{"text":"a","text":"b"}',400), (b"\xff",400), (b"x"*4097,413)):
            self.assertEqual(self.http(data, path="/v3/assistant", Content_Type="application/json")[0], status)
        self.assertIsNone(self.ask("¿Qué tengo hoy?")["action"])
        self.assertIsNone(self.ask("No enciendas la luz del salón")["action"])
        self.assertIsNone(self.ask("Enciende la luz del salón y apaga el ordenador")["action"])
        self.upstream.assert_not_called()

    def test_light_does_not_act_before_one_time_confirmation(self):
        action = self.ask("Enciende la luz del salón")["action"]
        self.assertEqual(action["preview"], "Encender salón")
        self.assertEqual(self.rpc("events", data={"personal":0})["actions"], [action])
        with self.assertRaises(a.Error) as ctx:
            self.app.assistant.confirm(b"other", action["id"], True)
        self.assertEqual(ctx.exception.status,410)
        self.upstream.assert_not_called()
        self.conn.getresponse.side_effect = [mcp.Response([]), mcp.Response({"entity_id":"light.one","state":"on"})]
        self.assertIn("encendidas", self.confirm(action)["text"])
        self.confirm(action, status=410)
        self.assertEqual(len(self.conn.request.call_args_list),2)
        method, path, body, headers = self.conn.request.call_args_list[0].args
        self.assertEqual((method,path),("POST","/api/services/light/turn_on"))
        self.assertEqual(json.loads(body),{"entity_id":["light.one"]})
        self.assertEqual(headers["Authorization"],"Bearer ha-test-only")
        self.assertEqual(self.conn.request.call_args_list[1].args[1],"/api/states/light.one")

    def test_catalan_alias_and_light_state(self):
        self.assertEqual(self.ask("Encén el llum del saló")["action"]["preview"],"Encendre salón")
        self.conn.getresponse.return_value=mcp.Response({"entity_id":"light.one","state":"off"})
        self.assertIn("apagada", self.ask("¿Está encendida la luz del salón?")["text"])
        self.assertEqual(self.conn.request.call_args.args[0],"GET")

    def test_reject_stale_uncertain_and_redirect(self):
        action = self.ask("Apaga la luz del salón")["action"]
        self.confirm(action,False)
        self.confirm(action,status=410)
        stale = self.ask("Apaga las luces")["action"]
        self.now += 120
        self.confirm(stale,status=410)
        self.upstream.assert_not_called()
        action = self.ask("Apaga las luces")["action"]
        self.conn.getresponse.return_value=mcp.Response([],status=301)
        self.assertIn("No he podido verificar",self.confirm(action)["text"])
        self.assertEqual(self.conn.request.call_count,1)
        self.confirm(action,status=410)

    def test_one_concurrent_winner(self):
        key = self.ask("Recuerda que me gusta el azul")["action"]["id"]
        client = server.fleet03.fingerprint(voice.TOKEN)
        def confirm(_):
            try:
                self.app.assistant.confirm(client,key,True)
                return 200
            except a.Error as ex:
                return ex.status
        with concurrent.futures.ThreadPoolExecutor(4) as threads:
            self.assertCountEqual(threads.map(confirm,range(4)),[200,410,410,410])
        self.assertEqual(len(self.state.notes()),1)

    def test_private_note_draft_and_forget(self):
        action=self.ask("Recuerda que me gusta el azul")["action"]
        self.assertFalse(self.state.notes())
        self.assertFalse(self.rpc("events", data={"personal":0})["actions"])
        self.confirm(action)
        self.restart()
        self.assertIn("azul",self.ask("¿Qué color me gusta?")["text"])
        self.confirm(self.ask("Olvida que me gusta el azul")["action"])
        self.assertFalse(self.state.notes())
        draft=self.ask("Contesta a ese mensaje diciendo que llegaré tarde")["action"]
        self.assertEqual((draft["kind"],draft["preview"]),("draft","llegaré tarde"))
        self.confirm(draft,status=403,path="device")
        self.assertIn("Android",self.confirm(draft)["text"])
        self.upstream.assert_not_called()

    def test_location_transition_and_deadlines(self):
        for text in ("Recuérdame comprar leche cuando salga del trabajo","Recuérdame comprar pan en 5 minutos",
                     "Recorda'm agafar el llibre quan arribi a casa","Recuérdame la lavadora en diez minutos"):
            action=self.ask(text)["action"]
            self.assertEqual(action["kind"], "reminder")
            self.confirm(action)
        self.restart()
        def location(inside):
            self.rpc("location", data={"inside":inside,"place":"work"})
        location(False)
        location(True)
        self.assertFalse(self.rpc("events")["events"])
        location(False)
        location(False)
        self.now+=300
        self.assertFalse(self.rpc("events", data={"personal":0})["events"])
        events=self.rpc("events")["events"]
        self.assertEqual([e["text"] for e in events],["comprar leche","comprar pan"])
        self.ask("Enciende la luz del salón")
        poll=self.rpc("events",data={"notifications":True})
        self.assertEqual(poll,{"actions":[],"events":[{"kind":"reminder","id":e["id"]} for e in events]})
        self.rpc("events",400,data={"notifications":1})
        self.restart()
        self.assertEqual(events,self.rpc("events")["events"])
        for event in events:
            self.rpc("ack",data={"id":event["id"]})
        self.now+=300
        self.assertEqual(self.rpc("events")["events"][0]["text"],"la lavadora")
        self.now+=7*86400
        self.assertFalse(self.rpc("events")["events"])

    def test_washer_notification_is_not_a_timer(self):
        for phrase in ("Hola Còdol, avísame cuando acabe la lavadora",
                       "Avísame cuando la lavadora termine, por favor",
                       "Avisa’m quan acabi la rentadora"):
            answer=self.ask(phrase)
            self.assertIsNone(answer["action"])
            self.assertIn("Mi Còdol",answer["text"])
        self.assertEqual(self.state.notes(True),[])
        self.state.home=None
        self.assertIn("sensor",self.ask("Avísame cuando termine la lavadora")["text"])
        self.assertIsNotNone(self.ask("Recuérdame la lavadora en diez minutos")["action"])

    def test_washer_survives_restart_and_reports_once(self):
        def sample(w):
            self.now+=30
            self.conn.getresponse.return_value=mcp.Response({"entity_id":"sensor.washer","state":str(w),
                                                            "attributes":{"unit_of_measurement":"W"}})
            return self.ask("¿Ha acabado la lavadora?")["text"]
        for _ in range(5):
            text=sample(600)
        self.assertIn("en marcha",text)
        for _ in range(5):
            self.assertIn("en marcha",sample(2))
        sample(250)
        self.restart()
        for _ in range(8):
            text=sample(1)
        self.assertIn("terminado",text)
        self.assertEqual([e["kind"] for e in self.rpc("events",data={"personal":0})["events"]],["washer"])

    def test_empremta_real_contract(self):
        self.conn.getresponse.side_effect=api.records("event")
        self.assertIn("Consulta de prueba",self.ask("¿Qué tengo hoy en la agenda?", personal=1)["text"])
        self.conn.getresponse.side_effect=api.records("email")
        self.assertIn("EXCERPT",self.ask("Lee mi último correo",personal=2)["text"])
        self.assertEqual(self.conn.request.call_count,4)
        self.assertIn("permiso", self.ask("¿Tengo algún correo importante?",personal=1)["text"])
        self.assertEqual(self.conn.request.call_count,4)

    def test_recall_requires_both_flags_and_excludes_other_speakers(self):
        question="¿Qué hablamos ayer sobre el proyecto?"
        self.ask(question)
        self.app.assistant.allow_recall=False
        self.ask(question,memory=True)
        self.upstream.assert_not_called()
        self.app.assistant.allow_recall=True
        self.conn.getresponse.return_value=mcp.Response(mcp.envelope({"memories":[
            dict(kind="message",who="user",text="Proyecto de prueba"),
            dict(kind="message",who="assistant",text="UNRELATED"),
            dict(kind="episode",who="user",text="UNRELATED")]}))
        result=self.ask(question,memory=True)
        self.assertIn("Proyecto de prueba",result["text"])
        self.assertNotIn("UNRELATED",str(result))
        call=json.loads(self.conn.request.call_args.args[2])["params"]
        self.assertEqual(call["name"],"recall")
        self.assertEqual(call["arguments"]["from"],"2026-12-28")

    def test_cover_and_temperature_guard(self):
        action=self.ask("Sube la persiana del salón")["action"]
        self.assertEqual(action["kind"],"cover")
        self.conn.getresponse.return_value=mcp.Response(
            {"entity_id":"cover.blind","state":"closed","attributes":{"device_class":"garage"}})
        self.assertIn("No he podido verificar", self.confirm(action)["text"])
        self.assertIsNone(self.ask("Pon el termostato del salón a 28 grados")["action"])
        action=self.ask("Pon el termostato del salón a 21 grados")["action"]
        self.conn.getresponse.return_value=mcp.Response({"unit_system":{"temperature":"°F"}})
        self.assertIn("No he podido verificar",self.confirm(action)["text"])
        self.assertTrue(all(call.args[0]=="GET" for call in self.conn.request.call_args_list))

    def test_cover_and_temperature_confirm(self):
        def blind(state):
            return mcp.Response({"entity_id":"cover.blind","state":state,"attributes":{"device_class":"blind"}})
        def t(value):
            return mcp.Response({"entity_id":"climate.one","state":"heat",
                                 "attributes":dict(temperature=value,current_temperature=20,min_temp=10,max_temp=30)})
        def unit():
            return mcp.Response({"unit_system":{"temperature":"°C"}})
        self.conn.getresponse.side_effect=[blind("closed"),mcp.Response([]),blind("opening"),
                                           unit(),t(20),mcp.Response([]),unit(),t(21)]
        self.confirm(self.ask("Sube la persiana del salón")["action"])
        self.confirm(self.ask("Pon el termostato del salón a 21 grados")["action"])
        posts=[call.args for call in self.conn.request.call_args_list if call.args[0]=="POST"]
        self.assertEqual([req[1] for req in posts],["/api/services/cover/open_cover","/api/services/climate/set_temperature"])
        self.assertEqual(json.loads(posts[-1][2]),{"entity_id":"climate.one","temperature":21})

    def test_openai_pcm_with_ascii_preview_then_device_confirmation(self):
        self.conn.getresponse.side_effect=[os02.transcript("Hola Còdol, enciende la luz del salón."), os02.reply()]
        status,head,pcm=self.post(X_Codol_Assistant="3",X_Codol_Persona="brisa")
        self.assertEqual((status,len(pcm)),(200,3200))
        self.assertIn(b"X-Codol-Kind: light",head)
        self.assertIn(b"X-Codol-Preview: ENCENDER SALON",head)
        self.assertIn(b"X-Codol-End: 1",head)
        self.assertIn(b"X-Codol-OS: 2",head)
        ident=re.search(rb"X-Codol-Action: ([a-f0-9]{32})",head)[1].decode()
        self.assertEqual(self.confirm(dict(id=ident),False,path="device"),b"CANCELADO.")
        self.assertEqual(self.conn.request.call_count,2)

    def test_battery_voice_cannot_expose_private_memory(self):
        for mask, memory, ok in ((0,"1",False),(1,"0",False),(1,"1",True)):
            self.conn.getresponse.side_effect=[os02.transcript("Recuerda que prefiero el té."), os02.reply()]
            status,head,_=self.post(settings=f"0,0,0,{mask}",X_Codol_Assistant="3",X_Codol_Memory=memory)
            self.assertEqual(status,200)
            self.assertEqual(b"X-Codol-Kind: memory" in head,ok)
        self.assertEqual(len(self.state.pending),1)
        self.assertFalse(self.state.notes())

    def test_gemini_pending_failure_cleanup_and_no_provider_control(self):
        self.app.config=dataclasses.replace(self.app.config,provider="gemini",model=server.GEMINI_MODEL,voice=None)
        def text(value):
            return api.gemini({"type":"model_output","content":[{"type":"text","text":value}]})
        self.conn.getresponse.side_effect=[text("Enciende la luz del salón."),mcp.Response({},status=500)]
        self.assertEqual(self.post(X_Codol_Assistant="3")[0],502)
        self.assertFalse(self.state.pending)
        self.conn.getresponse.side_effect=[text("Enciende la luz del salón"),api.output("audio")]
        self.assertEqual(self.post(X_Codol_Assistant="3")[0],200)
        self.assertEqual(len(self.state.pending),1)
        self.conn.getresponse.side_effect=[text("¿Cómo estás?"),text("Enciende la luz del salón"),api.output("audio")]
        status,head,_=self.post(X_Codol_Assistant="3")
        self.assertEqual(status,200)
        self.assertNotIn(b"X-Codol-Action",head)
        self.assertEqual(len(self.state.pending),1)


class Guards(unittest.TestCase):
    def test_origin_targets_and_secrets(self):
        for override in (dict(CODOL_HA_URL="https://user@ha.invalid"), dict(CODOL_HA_URL="http://ha.invalid"),
                         dict(CODOL_HA_URL="https://ha.invalid/path"),dict(CODOL_HA_LIGHTS='{"room":"lock.front"}'),
                         dict(CODOL_HA_LIGHTS='{"A":"light.foo","á":"light.bar"}'),
                         dict(CODOL_HA_WASHER="switch.power"), dict(CODOL_HA_COVERS='{"door":"lock.front"}')):
            with self.assertRaises(ValueError):
                h.Home.from_env(dict(ENV, **override))
        self.assertIsNone(a.Assistant.from_env(ENV))

    def test_no_false_completion_from_interruption(self):
        for phase in ("unknown","idle","finished"):
            previous,done=h.advance({},(phase,None),0)
            self.assertFalse(done)
        previous,_=h.advance({},("running",None),100)
        previous,done=h.advance(previous,("unknown",None),130)
        self.assertFalse(done)
        _,done=h.advance(previous,("finished",None),150)
        self.assertFalse(done)
        previous,_=h.advance({},("running",None),100)
        _,done=h.advance(previous,("finished",None),500)
        self.assertFalse(done)

    def test_dst_rejects_nonexistent_local_time(self):
        now=dt.datetime(2026,3,28,21,0,tzinfo=a.MADRID).timestamp()
        self.assertIsNone(a.when_data("llamar mañana a las 02:30",now,False))
