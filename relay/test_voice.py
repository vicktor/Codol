"""One simulated question through the real request handler, providers and MCP."""
import base64
import json
import ssl
import unittest
from types import SimpleNamespace
from unittest.mock import patch

import server as s
import test_server as voice
import test_empremta as personal


def gemini(*steps, status="completed"):
    return personal.Response({"status": status, "steps": steps})


def output(kind="text"):
    item = {"type": "text", "text": "Tienes una cita a mediodía."}
    if kind == "audio":
        item = {"type": "audio", "mime_type": "audio/wav",
                "data": base64.b64encode(voice.wav()).decode()}
    return gemini({"type": "model_output", "content": [item]})


def call(source="calendar", **overrides):
    args = {"source": source, "start": personal.DAY, "end": personal.DAY, "query": ""}
    return {"type": "function_call", "name": s.SEARCH["name"], "id": "test-call",
            "arguments": args, **overrides}


def openai(fc):
    tool = {"type": "function", "id": fc["id"],
            "function": {"name": fc["name"], "arguments": json.dumps(fc["arguments"])}}
    return personal.Response({"choices": [{"message": {"tool_calls": [tool]}, "finish_reason": "tool_calls"}]})


def records(kind):
    other = personal.summary("unrelated", "note", title="UNRELATED")
    head = personal.summary("record-id", kind)
    detail = personal.message("record-id", kind=kind, starts=personal.WHEN,
                              title="Consulta de prueba", author="Ponente", text="EXCERPT")
    return [personal.Response(personal.envelope({"items": [other, head]})),
            personal.Response(personal.envelope(detail, 2))]


class VoiceTools(unittest.TestCase):
    http = voice.RelayTests.http

    def setUp(self):
        for name in ("socket.socket", "socket.getaddrinfo"):
            self.enterContext(patch(name, side_effect=AssertionError("unexpected network operation")))
        self.upstream = self.enterContext(patch("server.http.client.HTTPSConnection"))
        self.conn = self.upstream.return_value
        self.conn.sock = None

    def configure(self, provider="gemini", enabled=True, **options):
        mapping = {"CODOL_TOKEN": voice.TOKEN, "CODOL_PROVIDER": provider,
                   "GEMINI_API_KEY": "google-test", "OPENAI_API_KEY": "openai-test", **options}
        if enabled:
            mapping["CODOL_EMPREMTA_TOKEN"] = personal.TOKEN
        config = s.Config.from_env(mapping)
        self.app = SimpleNamespace(config=config, quota=s.Quota(12))
        self.assertNotIn(personal.TOKEN, repr(config))

    def submit(self, *answers, status=200):
        self.conn.getresponse.side_effect = answers
        code, _, data = self.http()
        self.assertEqual(code, status)
        if code == 200:
            self.assertEqual(len(data), 3200)
        bodies = []
        for request in self.conn.request.call_args_list:
            _, path, raw, headers = request.args
            bodies.append(json.loads(raw))
            self.assertNotIn(voice.TOKEN, str(request))
            if path == "/mcp":
                self.assertEqual(headers["Authorization"], "Bearer " + personal.TOKEN)
                self.assertNotIn("google-test", str(request))
                self.assertNotIn("openai-test", str(request))
                self.assertNotIn(b"audio", raw)
                self.assertIn(bodies[-1]["params"]["name"], ("review_period", "read_item"))
            else:
                self.assertNotIn(personal.TOKEN, str(request))
                self.assertNotIn(b"UNRELATED", raw)
                self.assertNotIn(b"record-id", raw)
                self.assertIs(bodies[-1]["store"], False)
                if self.app.config.provider == "gemini":
                    self.assertEqual(path, "/v1beta/interactions")
                    self.assertEqual(headers["x-goog-api-key"], "google-test")
                    self.assertNotIn("openai-test", str(request))
                else:
                    self.assertEqual(path, "/v1/chat/completions")
                    self.assertEqual(headers["Authorization"], "Bearer openai-test")
                    self.assertNotIn("google-test", str(request))
        return bodies

    def test_select_voice_and_personality_for_conversation_only(self):
        style = "Tono tranquilo, natural y breve."
        for provider, name in (("gemini", "Sulafat"), ("openai", "coral")):
            with self.subTest(provider=provider):
                opts = {"CODOL_VOICE": name, "CODOL_PERSONALITY": style}
                self.configure(provider, enabled=False, **opts)
                self.assertNotIn(style, repr(self.app.config))
                self.conn.request.reset_mock()
                if provider == "gemini":
                    reply = output("audio")
                    request, tts = self.submit(output(), reply)
                    system = request["system_instruction"]
                    turn = request["input"][-1]
                    self.assertNotIn(style, str(tts))
                    self.assertEqual(tts["generation_config"]["speech_config"], [{"voice": name}])
                else:
                    request, = self.submit(voice.ApiReply(voice.api_response()))
                    system = request["messages"][0]["content"]
                    turn = request["messages"][-1]
                    self.assertEqual(request["audio"]["voice"], name)
                self.assertNotIn(style, system)
                self.assertIn("Eres Pelusa", system)
                self.assertTrue(s.CATALOG["character"].strip())
                self.assertIn(s.CATALOG["character"], system)
                self.assertNotIn(s.CATALOG["character"], str(turn))
                self.assertIn("No tienes acceso a correo", system)
                self.assertNotIn("tools", request)
                self.assertIn(style, turn["content"][-1]["text"])
                self.assertIn(s.VOICE_TURN, turn["content"][-1]["text"])
                for greeting in (True, False):
                    self.configure(provider, enabled=not greeting, **opts)
                    self.conn.getresponse.side_effect = [
                        output("audio") if provider == "gemini" else voice.ApiReply(voice.api_response())]
                    day = dict(first=None, events=0, emails=0, incomplete=False)
                    hints = s.ReplyHints(gesture="mail")
                    with patch("server.empremta.today", return_value=day) as today:
                        s.answer(None, self.app.config, greeting=greeting, hints=hints)
                    self.assertEqual(today.call_count, int(not greeting))
                    self.assertIsNone(hints.gesture)
                    body = json.loads(self.conn.request.call_args.args[2])
                    self.assertNotIn(style, str(body))
                    self.assertNotIn(s.CATALOG["character"], str(body))
                    self.assertNotIn("tools", body)
                    if provider == "gemini":
                        self.assertEqual(body["generation_config"]["speech_config"], [{"voice": name}])
                    else:
                        self.assertEqual(body["audio"]["voice"], name)

    def test_gesture_priority_word_boundaries_and_fallback(self):
        examples = [
            {"id":"hug\r\nX-Test: secret", "phrases":["lunes"]},
            {"id":["mail"], "phrases":["lunes"]},
            {"id":"hug", "phrases":["¡Lo siento!", "qué difícil"]},
            {"id":"calendar", "phrases":[None, "", "cita"]},
        ]
        with patch.object(s, "REACTIONS", tuple(s._reactions(examples))):
            for value, expected in (
                    ("¿La cita? Lo... siento, ¿te ayudo?", "hug"),
                    ("QUE\u0301_DÍFICIL.", "hug"),
                    ("La CITA.", "calendar"), ("solicita un adelanto", None),
                    ("precita, citas, cita2, 1cita", None), ("Lunes.", None),
                    ("¿Continuamos?  \n", "question"), ("¿Continuamos? Vale.", None),
                    ("", None), (" ?  ", None), (None, None), ([], None), ("cita"*600+"?", None)):
                with self.subTest(text=value):
                    self.assertEqual(s.reply_gesture(value), expected)
        self.assertTrue(s.REACTIONS)
        for code, phrase in s.REACTIONS:
            self.assertIn(code, s.GESTURES)
            self.assertTrue(phrase.strip())
        self.upstream.assert_not_called()

    def test_http_only_transmits_allowlisted_gesture_for_spoken_response(self):
        code, phrase = s.REACTIONS[0]
        text = f"TRANSCRIPT_MUST_NOT_LEAK {phrase}?"
        response = json.loads(voice.api_response())
        message = response["choices"][0]["message"]
        message["audio"]["transcript"] = text
        step = {"type":"model_output", "content":[{"type":"text", "text":text}]}
        for provider, replies in (
                ("openai", [personal.Response(response)]),
                ("gemini", [gemini(step), output("audio")])):
            with self.subTest(provider=provider):
                self.configure(provider, enabled=False)
                self.conn.request.reset_mock()
                self.conn.getresponse.side_effect = replies
                status, headers, pcm = self.http()
                self.assertEqual(status, 200)
                self.assertEqual(pcm, s.pcm_output(voice.wav()))
                self.assertEqual(self.conn.request.call_count, len(replies))
                self.assertNotIn(b"TRANSCRIPT_MUST_NOT_LEAK", headers)
                self.assertEqual([line for line in headers.splitlines() if line.startswith(b"X-Codol-")],
                                 [b"X-Codol-Gesture: " + code.encode()])
        # A non-spoken content field cannot trigger an animation.
        self.configure("openai", enabled=False)
        message["content"] = text
        for value in (None, ["cita"], "", "Sin pistas de prueba."):
            message["audio"]["transcript"] = value
            self.conn.getresponse.side_effect = [personal.Response(response)]
            status, headers, pcm = self.http()
            self.assertEqual(status, 200)
            self.assertNotIn(b"X-Codol-Gesture", headers)
            self.assertEqual(pcm, s.pcm_output(voice.wav()))

    def test_validate_voice_and_style_without_leaking_input(self):
        settings = {"CODOL_TOKEN": voice.TOKEN, "OPENAI_API_KEY": "openai-test",
                    "CODOL_EMPREMTA_TOKEN": personal.TOKEN}
        for provider, default in (("gemini", "Kore"), ("openai", "alloy")):
            self.configure(provider)
            self.assertEqual(self.app.config.voice, default)
            self.assertEqual(self.app.config.personality, s.CATALOG["personality"])
            for name in s.CATALOG[provider]:
                self.configure(provider, CODOL_VOICE=name)
                self.assertEqual(self.app.config.voice, name)
        edge = "á" * 449 + "\nX"
        self.assertEqual(s.Config.from_env({**settings, "CODOL_PERSONALITY": edge}).personality, edge)
        for invalid in ("", " \n ", edge+"!", "Tono\ttranquilo", "\r", "\x00", "\x7f",
                        "A\u202eB", "X\ud800", "Voz " + personal.TOKEN, voice.TOKEN, "openai-test",
                        "Clave sk-fake", "AIzafake", "clave AQ.fake", "emp_example", "Bearer secret"):
            with self.assertRaisesRegex(ValueError, "^Revisa CODOL_PERSONALITY") as failure:
                s.Config.from_env({**settings, "CODOL_PERSONALITY": invalid})
            if invalid.strip():
                self.assertNotIn(invalid, str(failure.exception))
        for provider, name in (("openai", "Kore"), ("gemini", "alloy"), ("openai", ""), ("gemini", "puck")):
            with self.assertRaisesRegex(ValueError, "CODOL_VOICE"):
                self.configure(provider, CODOL_VOICE=name)
        self.upstream.assert_not_called()

    def test_calendar_gemini(self):
        self.configure()
        thought = {"type": "thought", "signature": "test-only"}
        a, b, c, d, e = self.submit(gemini(thought, call(), status="requires_action"),
                                    *records("event"), output(), output("audio"))
        self.assertEqual(a["model"], s.GEMINI_MODEL)
        self.assertEqual(a["input"][0]["content"][0]["mime_type"], "audio/wav")
        self.assertEqual(a["tools"][0]["name"], s.SEARCH["name"])
        self.assertEqual(d["input"][1], thought)
        self.assertEqual(d["input"][-1]["call_id"], "test-call")
        self.assertIn("EXCERPT", str(d))
        self.assertEqual(e["model"], s.GEMINI_TTS)
        self.assertNotIn("EXCERPT", str(e))
        self.assertNotIn("tools", e)
        self.assertNotIn("data", e["input"][0]["content"][0])
        self.assertEqual([x.args[0] for x in self.upstream.call_args_list],
                         ["generativelanguage.googleapis.com", "empremta.bauber.xyz",
                          "generativelanguage.googleapis.com", "generativelanguage.googleapis.com"])

    def test_email_openai(self):
        self.configure("openai")
        a, b, c, d = self.submit(openai(call("email")), *records("email"),
                                  voice.ApiReply(voice.api_response()))
        self.assertFalse(a["parallel_tool_calls"])
        self.assertEqual(d["tool_choice"], "none")
        tool = d["messages"][-1]
        self.assertEqual(tool["role"], "tool")
        self.assertEqual(tool["tool_call_id"], "test-call")
        self.assertIn("EXCERPT", tool["content"])

    def test_no_background_calls(self):
        self.configure(enabled=False)
        request, tts = self.submit(output(), output("audio"))
        self.assertNotIn("tools", request)
        self.assertNotIn("tools", tts)
        self.configure("openai")
        self.conn.request.reset_mock()
        self.assertEqual(len(self.submit(voice.ApiReply(voice.api_response()))), 1)

    def test_disallowed_calls(self):
        for enabled, fc in [(False, call()), (True, call(name="send_email")),
                            (True, call("messages")), (True, call(arguments={"url": "https://example.org"}))]:
            self.configure(enabled=enabled)
            self.conn.request.reset_mock()
            self.assertEqual(len(self.submit(gemini(fc, status="requires_action"), status=502)), 1)

    def test_single_lookup_even_after_untrusted_content(self):
        self.configure()
        cases = self.submit(gemini(call(), status="requires_action"), *records("event"),
                            gemini(call("email"), status="requires_action"), status=502)
        self.assertEqual(len(cases), 4)

    def test_bounded_interval(self):
        self.configure("openai")
        fc = call()
        fc["arguments"]["start"] = "2026-01-01"
        a, b = self.submit(openai(fc), voice.ApiReply(voice.api_response()))
        self.assertIn("error", b["messages"][-1]["content"])

    def test_unavailable_is_not_empty(self):
        self.configure("openai")
        a, b, c = self.submit(openai(call()), personal.Response({}, status=401),
                              voice.ApiReply(voice.api_response()))
        self.assertIn("error", json.loads(c["messages"][-1]["content"]))

    def test_tts_and_provider_failures(self):
        self.configure()
        for replies, code in [([output(), output()], 502), ([gemini(status="incomplete")], 502),
                              ([output(), TimeoutError()], 504), ([personal.Response({}, 429)], 503)]:
            self.conn.request.reset_mock()
            self.submit(*replies, status=code)
            self.assertEqual(self.conn.request.call_count, len(replies))

    def test_credential_separation(self):
        for cfg in [{"CODOL_PROVIDER": "gemini"}, {"CODOL_PROVIDER": "invalid"},
                    {"CODOL_TOKEN": personal.TOKEN}, {"OPENAI_API_KEY": personal.TOKEN},
                    {"CODOL_EMPREMTA_TOKEN": "emp_" + "Z"*43},
                    {"CODOL_EMPREMTA_TOKEN": personal.TOKEN, "CODOL_EMPREMTA_URL": "https://example.org"}]:
            with self.assertRaises(ValueError):
                s.Config.from_env({"CODOL_TOKEN": voice.TOKEN, "OPENAI_API_KEY": "fake", **cfg})
        self.upstream.assert_not_called()

    def test_upstream_error_categories_without_response_text(self):
        self.configure("openai", enabled=False)
        for status, value, code in (
                (400, {"details":[{"reason":"API_KEY_INVALID"}]}, "auth"),
                (400, {"param":"model"}, "model"), (400, {}, "request"),
                (401, {}, "auth"), (403, {}, "auth"), (404, {}, "model"),
                (429, {"code":"insufficient_quota"}, "billing"), (402, {}, "billing"),
                (429, {"code":"rate_limit_exceeded"}, "quota"), (500, {}, "provider")):
            body = json.dumps({"error":{"message":"NEVER_RETURN", **value}}).encode()
            self.conn.getresponse.side_effect = [voice.ApiReply(body, status)]
            with self.assertRaises(s.RelayError) as error:
                s.answer(voice.AUDIO, self.app.config)
            self.assertEqual(error.exception.code, code)
            self.assertNotIn("NEVER_RETURN", str(error.exception))
        for failure, code in ((ssl.SSLCertVerificationError(), "certificate"),
                              (TimeoutError(), "timeout"), (OSError(), "network")):
            self.conn.getresponse.side_effect = [failure]
            with self.assertRaises(s.RelayError) as error:
                s.answer(voice.AUDIO, self.app.config)
            self.assertEqual(error.exception.code, code)

    def test_unknown_wav_lengths_and_extra_chunks(self):
        original = voice.wav()
        expected = s.pcm_output(original)
        for length_offset in ((4,), (40,), (4,40)):
            raw = bytearray(original)
            for index in length_offset:
                raw[index:index+4] = b"\xff" * 4
            self.assertEqual(s.pcm_output(raw), expected)
        raw[36:36] = b"JUNK\x03\x00\x00\x00abc\x00"
        self.assertEqual(s.pcm_output(raw), expected)
        with self.assertRaises(s.RelayError):
            s.pcm_output(raw[:-1])
        with self.assertRaises(s.RelayError):
            s.pcm_output(original[:-2])

    def test_dialogue_rejects_personal_tokens(self):
        self.configure("openai", enabled=True)
        with self.assertRaises(s.RelayError):
            s.answer(voice.AUDIO, self.app.config, [])
        with self.assertRaises(s.RelayError):
            s.answer(None, self.app.config, greeting=True)
        self.upstream.assert_not_called()


if __name__ == "__main__":
    unittest.main()
