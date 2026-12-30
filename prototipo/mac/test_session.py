"""No sockets, recordings, real credentials or paid requests."""
import base64
from contextlib import redirect_stdout
import io
import json
import os
import subprocess
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from uuid import uuid4
import session


class TestGui(unittest.TestCase):
    def test_isolated_script(self):
        # With no Empremta selected, summary must fail locally. Inherited
        # shell settings must not override anything the app chose.
        commands = b'{"provider":"openai","key":"mock-key","personal":""}\n' + (
            b'x' * 700000 + b'\n{"summary":true}\n{"voice":"AA=="}\n')
        result = subprocess.run(
            [session.sys.executable, "-IB", str(session.HERE / "session.py"), "--gui"],
            cwd=session.HERE.parent, capture_output=True, timeout=10, input=commands,
            env={"CODOL_PORT": "invalid", "CODOL_EMPREMTA_TOKEN": "invalid",
                 "CODOL_VOICE": "invalid", "CODOL_PERSONALITY": "sk-fake"})
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, b"")
        self.assertEqual([json.loads(line) for line in result.stdout.splitlines()],
                         [{"ready": True}, {"status": 413}, {"status": 403}, {"status": 400}])

    def run_gui(self, data, expected=0):
        with patch.object(session.sys, "stdin", io.TextIOWrapper(io.BytesIO(data))), \
                patch.object(session.relay, "VoiceServer") as server, \
                redirect_stdout(io.StringIO()) as out:
            self.assertEqual(session.gui_session(), expected)
            server.assert_not_called()
        self.assertNotIn("mock-key", out.getvalue())
        self.assertNotIn("emps_", out.getvalue())
        return [json.loads(line) for line in out.getvalue().splitlines()]

    def test_startup_error_is_private(self):
        for bad in (b'{"provider":"openai","key":"mock-key","personal":"bad"}\n',
                    b'{"provider":"gemini","key":"sk-mock-key"}\n',
                    b'{"provider":"other","key":"mock-key"}\n',
                    b'{"provider":[],"key":"mock-key"}\n', b'{"key":"mock-key"}\n',
                    b'{"provider":"openai","key":"mock-key"}', b'\xff\n', b'x' * 4096 + b'\n'):
            reply, = self.run_gui(bad, expected=1)
            self.assertEqual(set(reply), {"error"})

    def test_voice_and_personality_are_session_options_only(self):
        opts = {"provider": "openai", "key": "mock-key", "voice": "marin",
                "personality": "Habla con calma.\nExplica con ejemplos."}
        script = [opts, {"greeting": True}, self.question(str(uuid4()), 1),
                  {"voice": self.question(None, 2)["voice"], "personality": "Otra"},
                  {"greeting": True, "voice": "shimmer"}]
        data = b"".join(json.dumps(item).encode() + b"\n" for item in script)
        with patch.object(session.relay, "provider_json", return_value=self.openai_reply(b"\x00\x05" * 4000)) as api:
            ready, *results = self.run_gui(data)
            self.assertEqual(ready, {"ready": True})
            self.assertEqual([x["status"] for x in results], [200, 200, 400, 400])
            preview, question = api.call_args_list
            for call in (preview, question):
                self.assertEqual(call.args[1]["audio"]["voice"], opts["voice"])
                self.assertEqual(call.args[0].personality, opts["personality"])
            self.assertNotIn("Habla con calma", str(preview.args[1]))
            self.assertIn("Habla con calma", str(question.args[1]))
        for bad in ({"voice": "Kore"}, {"voice": []}, {"personality": ""},
                    {"personality": "Estilo privado mock-key"}, {"personality": 10},
                    {"personality": "Estilo privado" + "á" * 450}):
            line = json.dumps({**opts, **bad}, ensure_ascii=False).encode() + b"\n"
            reply, = self.run_gui(line, expected=1)
            self.assertEqual(set(reply), {"error"})
            self.assertNotIn("Estilo privado", reply["error"])

    def test_audio_and_summary(self):
        token = "emps_" + "0" * 43
        pcm = b"\xff" * session.relay.MAX_INPUT
        voice = base64.b64encode(pcm).replace(b"/", b"\\/")
        data = (json.dumps({"provider": "gemini", "key": "mock-key", "personal": token}).encode()
                + b'\n{"voice":"' + voice + b'"}\n{"summary":true}\n')
        day = "02,01,1435,0"
        with patch.object(session.relay, "answer", side_effect=[(b"\x00\x01", None),
                                                                (b"\x01\x02", day)]) as answer:
            self.assertEqual(self.run_gui(data), [{"ready": True},
                             {"status": 200, "audio": "AAE=", "day": None},
                             {"status": 200, "audio": "AQI=", "day": day}])
        first, second = answer.call_args_list
        self.assertEqual(first.args[0], pcm)
        self.assertIsNone(second.args[0])
        self.assertEqual(first.args[1].provider, "gemini")
        self.assertEqual(first.args[1].empremta_token, token)

    def test_synthetic_provider_round_trip(self):
        pcm = b"\x00\x01" * 4000
        message = b'{"voice":"' + base64.b64encode(pcm) + b'"}\n'
        wav = base64.b64encode(session.relay.wav_input(pcm)).decode()
        spoken = b"\x01\x02" * 5000
        response = self.openai_reply(spoken)
        with patch.object(session.relay, "provider_json", return_value=response) as provider:
            ready, reply = self.run_gui(b'{"provider":"openai","key":"mock-key"}\n' + message)
            self.assertEqual(ready, {"ready": True})
            self.assertEqual(reply["status"], 200)
            self.assertEqual(base64.b64decode(reply["audio"]), spoken)
            payload = provider.call_args.args[1]
            self.assertEqual(payload["messages"][-1]["content"][0]["input_audio"]["data"], wav)

    @staticmethod
    def openai_reply(raw, transcript="De acuerdo."):
        wav = base64.b64encode(session.relay.wav_input(raw)).decode()
        return {"choices": [{"finish_reason": "stop", "message": {
            "audio": {"data": wav, "transcript": transcript}}}]}

    @staticmethod
    def question(identifier, sample):
        return {"voice": base64.b64encode(bytes([sample, 1]) * 4000).decode(),
                "dialogue": identifier}

    def dialogue_script(self, provider, commands, replies):
        init = {"provider": provider, "key": "mock-key", "personal": "emps_" + "Z" * 43}
        script = b"".join(json.dumps(item).encode() + b"\n" for item in [init, *commands])
        with patch.object(session.relay, "provider_json", side_effect=replies) as api, \
                patch.object(session.relay.empremta, "lookup") as lookup:
            ready, *results = self.run_gui(script)
            self.assertEqual(ready, {"ready": True})
            lookup.assert_not_called()
        for request in api.call_args_list:
            self.assertFalse(request.args[1]["store"])
            self.assertNotIn("emps_", str(request.args[1]))
        return results, [request.args for request in api.call_args_list]

    def test_pipe_gesture_never_includes_transcript_or_history(self):
        uid = str(uuid4())
        commands = [{"greeting": True}, self.question(uid, 1), self.question(uid, 2),
                    {"voice": self.question(uid, 3)["voice"]}]
        spoken = b"\x00\x05" * 4000
        transcripts = ["¡FELIZ CUMPLEAÑOS, TEXTO_PRIVADO!", "Una respuesta.", "¿Qué opinas?"]
        def result(kind, **fields):
            return {"status": "completed", "steps": [
                {"type": "model_output", "content": [{"type": kind, **fields}]}]}
        wav = base64.b64encode(session.relay.wav_input(spoken)).decode()
        speech = result("audio", data=wav)
        gemini = [speech]
        for text in transcripts:
            gemini.extend([result("text", text=text), speech])
        openai = [self.openai_reply(spoken, text) for text in [transcripts[0], *transcripts]]
        for provider, replies in (("gemini", gemini), ("openai", openai)):
            with self.subTest(provider=provider):
                results, calls = self.dialogue_script(provider, commands, replies)
                self.assertEqual(len(calls), len(replies))
                expected = {"status": 200, "audio": base64.b64encode(spoken).decode(), "day": None}
                self.assertEqual(results, [expected, dict(expected, gesture="birthday"),
                                           expected, dict(expected, gesture="question")])

    def test_followups_bounded_cleared_on_stop_or_new_wake(self):
        current, fresh = str(uuid4()).upper(), str(uuid4())
        commands = [self.question(current, x) for x in range(1, 6)]
        commands += [self.question(fresh, 6), {"reset": True}, self.question(fresh, 7)]
        replies = [self.openai_reply(b"\x07\x07" * 4000, f"Respuesta {x}") for x in range(1, 8)]
        results, calls = self.dialogue_script("openai", commands, replies)
        self.assertEqual([item["status"] for item in results], [200] * len(commands))
        self.assertEqual(results[-2], {"status": 200})
        self.assertEqual(len(calls), 7)
        for config, payload, _ in calls:
            self.assertFalse(config.empremta_token)
            self.assertNotIn("tools", payload)
            self.assertNotIn("dialogue", payload)
        turns = [body["messages"] for _, body, _ in calls]
        self.assertEqual([len(messages) for messages in turns], [2, 4, 6, 8, 8, 2, 2])
        self.assertEqual(turns[1][1], turns[0][1])
        self.assertEqual(turns[1][2], {"role":"assistant", "content":"Respuesta 1"})
        self.assertNotEqual(turns[1][-1], turns[0][-1])
        self.assertNotIn("Respuesta 1", str(turns[4]))
        self.assertIn("Respuesta 2", str(turns[4]))

    def test_manual_requests_and_greeting_are_separate(self):
        uid = str(uuid4())
        commands = [{"greeting": True}, self.question(uid, 1), {"voice":self.question(uid, 2)["voice"]},
                    self.question(uid, 3), {"greeting": True}, self.question(uid, 4)]
        replies = [self.openai_reply(b"\x08\x02" * 4000)] * len(commands)
        results, calls = self.dialogue_script("openai", commands, replies)
        self.assertEqual([item["status"] for item in results], [200] * len(commands))
        for i, (config, body, _) in enumerate(calls):
            self.assertEqual(len(body["messages"]), 2)
            self.assertEqual(bool(config.empremta_token), i == 2)
            self.assertEqual("tools" in body, i == 2)
            if i in (0, 4):
                self.assertEqual(body["messages"][-1]["content"], session.relay.GREETING)
                self.assertNotIn("input_audio", str(body))

    def test_gemini_roundtrip_and_signed_history(self):
        uid = str(uuid4())
        commands = [{"greeting": True}, self.question(uid, 1), self.question(uid, 2)]
        def result(kind, **fields):
            return {"status": "completed", "steps": [
                {"type": "model_output", "content": [{"type": kind, **fields}]}]}
        wav = base64.b64encode(session.relay.wav_input(b"\x00\x05" * 4000)).decode()
        speech = result("audio", data=wav)
        first = result("text", text="Hablamos de una película.")
        first["steps"].insert(0, {"type": "thought", "signature": "test_only"})
        results, calls = self.dialogue_script("gemini", commands, [
            speech, first, speech, result("text", text="De aventuras."), speech])
        self.assertEqual([item["status"] for item in results], [200] * len(commands))
        self.assertEqual(len(calls), 5)
        for i, (config, body, _) in enumerate(calls):
            self.assertFalse(config.empremta_token)
            self.assertNotIn("tools", body)
            if i in (0, 2, 4):
                self.assertEqual(len(body["input"]), 1)
                self.assertNotIn("data", str(body["input"]))
        self.assertEqual(calls[0][1]["input"][0]["content"][0]["text"], session.relay.GREETING)
        first_input, _, second_input, _ = [p["input"] for _, p, _ in calls[1:]]
        self.assertEqual(second_input[:-1], first_input + first["steps"])
        self.assertNotEqual(second_input[-1], first_input[0])

    def test_failure_does_not_save_unanswered_turns_or_echo(self):
        uid = str(uuid4())
        commands = [self.question(uid, x) for x in range(1, 6)]
        success = self.openai_reply(b"\x03\x05" * 4000)
        echo = self.openai_reply(b"\x02\x01" * 4000)
        results, calls = self.dialogue_script("openai", commands, [
            success, echo, session.relay.RelayError(502, "auth"), TimeoutError("mock-key"), success])
        self.assertEqual(results[1:4], [{"status":502, "error":"echo"},
                                       {"status":502, "error":"auth"},
                                       {"status":504, "error":"timeout"}])
        self.assertEqual([len(p["messages"]) for _, p, _ in calls], [2, 4, 4, 4, 4])
        self.assertEqual(calls[4][1]["messages"][1], calls[0][1]["messages"][1])

    def test_strict_dialogue_and_reset_even_when_limited(self):
        uid = str(uuid4())
        config = session.voice_config("mock-key", "openai", "", {})
        quota = session.relay.Quota(1)
        dialogue = session.Dialogue()
        def request(fields):
            return session.gui_request(json.dumps(fields).encode(), config, quota, dialogue)
        with patch.object(session.relay, "provider_json", return_value=self.openai_reply(b"\x03\x02" * 4000)) as api:
            for fields in ({"reset":1}, {"greeting":1}, {"voice":"AA==", "greeting":True},
                           {"summary":True, "dialogue":uid}, {"reset":True, "dialogue":uid},
                           self.question(None, 1), self.question("", 2), self.question("bad-id", 1)):
                self.assertEqual(request(fields), {"status":400})
            self.assertEqual(request(self.question(uid, 1))["status"], 200)
            self.assertEqual(request(self.question(uid, 2))["status"], 429)
            self.assertTrue(dialogue.turns)
            self.assertEqual(request({"reset":True}), {"status":200})
            self.assertFalse(dialogue.turns)
            api.assert_called_once()

    def test_invalid_queries_and_quota(self):
        config = session.voice_config("mock-key", "openai", "", {})
        quota = session.relay.Quota(2)
        def request(fields):
            return session.gui_request(json.dumps(fields).encode(), config, quota)
        def voice(pcm):
            return request({"voice": base64.b64encode(pcm).decode()})
        with patch.object(session.relay, "answer", side_effect=[session.relay.RelayError(502),
                                                                RuntimeError("mock-key")]) as answer:
            for fields in ([], {"summary": 1}, {"voice": "***"}, {"voice": 5},
                           {"summary": True, "voice": ""}):
                self.assertEqual(request(fields), {"status": 400})
            self.assertEqual(request({"summary": True}), {"status": 403})
            for pcm in (b"x" * 7998, b"x" * 8001, b"RIFF1234WAVE" + b"x" * 8000):
                self.assertEqual(voice(pcm), {"status": 400})
            self.assertEqual(voice(b"x" * 256002), {"status": 413})
            answer.assert_not_called()
            for status in (502, 500, 429):
                self.assertEqual(voice(b"x" * 8000), {"status": status})
            self.assertEqual(answer.call_count, 2)


class TestSession(unittest.TestCase):
    def test_isolation_and_shutdown(self):
        tokens = set()
        inherited = {"OPENAI_API_KEY": "stale-provider", "GEMINI_API_KEY": "stale-other",
                     "CODOL_TOKEN": "stale-local", "CODOL_EMPREMTA_TOKEN": "stale-private",
                     "CODOL_PERSONAL": "1", "CODOL_PROVIDER": "other", "CODOL_PORT": "8788",
                     "CODOL_TIMEOUT": "39", "CODOL_MODEL": "fake-model", "CODOL_TTS_MODEL": "fake-tts",
                     "CODOL_VOICE": "mock-voice", "CODOL_PERSONALITY": "mock-style",
                     "CODOL_EMPREMTA_URL": "https://empremta.bauber.xyz/mcp", "OTHER_TOOL_TOKEN": "dummy"}

        def config(env):
            return SimpleNamespace(token=env["CODOL_TOKEN"], port=int(env["CODOL_PORT"]))

        for provider in ("openai", "gemini"):
            for personal in (None, "mock-private-token"):
                return_code = int(bool(personal))
                with patch.dict(os.environ, inherited, clear=True), \
                     patch.object(session.relay.Config, "from_env", side_effect=config) as load, \
                     patch.object(session.relay, "VoiceServer") as server, \
                     patch.object(session.subprocess, "call", return_value=return_code) as start, \
                     redirect_stdout(io.StringIO()) as output:
                    self.assertEqual(session.session("mock-provider-key", provider, personal), return_code)
                    self.assertEqual(os.environ, inherited)
                    raw = load.call_args.args[0]
                    self.assertEqual(raw[f"{provider.upper()}_API_KEY"], "mock-provider-key")
                    self.assertEqual(raw["CODOL_PROVIDER"], provider)
                    self.assertEqual(raw.get("CODOL_EMPREMTA_TOKEN"), personal)
                    self.assertEqual("CODOL_EMPREMTA_URL" in raw, bool(personal))
                    self.assertEqual(raw["CODOL_MODEL"], "fake-model")
                    self.assertEqual(raw["CODOL_TIMEOUT"], "39")
                    self.assertEqual(raw["CODOL_TTS_MODEL"], "fake-tts")
                    self.assertEqual(raw["CODOL_VOICE"], "mock-voice")
                    self.assertEqual(raw["CODOL_PERSONALITY"], "mock-style")
                    self.assertNotIn("stale-", str(raw))
                    self.assertNotIn("mock-", str(start.call_args) + output.getvalue())
                    env = start.call_args.kwargs["env"]
                    self.assertEqual(env, {"CODOL_TOKEN": raw["CODOL_TOKEN"], "CODOL_PORT": "8788",
                                           "CODOL_PROVIDER": provider, "CODOL_PERSONAL": str(return_code)})
                    self.assertEqual(env["CODOL_TOKEN"], server.call_args.args[0].token)
                    tokens.add(env["CODOL_TOKEN"])
                    server.return_value.__enter__.return_value.shutdown.assert_called_once()
        self.assertEqual(len(tokens), 4)

    def test_cli(self):
        for choices, secrets, expected in (
                (["1", ""], ["provider"], ("provider", "openai", None)),
                (["2", "s"], ["provider", "private"], ("provider", "gemini", "private")),
                (["", "n"], ["provider"], ("provider", "gemini", None)),
                (["3", "openai", "no"], ["provider"], ("provider", "openai", None)),
                (["2"], [""], None),
                (["1", "sí"], ["provider", ""], None)):
            with patch.dict(os.environ, {"CODOL_PROVIDER": "gemini"}, clear=True), \
                 patch.object(session.sys.stdin, "isatty", return_value=True), \
                 patch("builtins.input", side_effect=choices), \
                 patch.object(session.getpass, "getpass", side_effect=secrets) as password, \
                 patch.object(session, "session", return_value=0) as start, \
                 redirect_stdout(io.StringIO()) as output:
                self.assertEqual(session.main(), 0)
                if expected:
                    start.assert_called_once_with(*expected)
                else:
                    start.assert_not_called()
                self.assertEqual(password.call_count, len(secrets))
                if len(secrets) > 1:
                    self.assertIn("oír la respuesta", output.getvalue())
                    self.assertIn("extractos", output.getvalue())

    def test_secret_prompt_never_falls_back_to_echo(self):
        with patch.object(session.sys.stdin, "isatty", return_value=True), \
             patch("builtins.input", return_value="1"), \
             patch.object(session.getpass, "getpass", side_effect=session.getpass.GetPassWarning()), \
             patch.object(session, "session") as start, redirect_stdout(io.StringIO()):
            with self.assertRaises(SystemExit):
                session.main()
            start.assert_not_called()

    def test_toolchain_environment(self):
        blocked = ("CODOL_TOKEN", "CODOL_EMPREMTA_URL", "CODOL_EMPREMTA_TOKEN", "EMPREMTA_TOKEN",
                   "OPENAI_API_KEY", "GEMINI_API_KEY", "GOOGLE_API_KEY", "OTHER_TOOL_KEY")
        env = dict.fromkeys(blocked, "dummy")
        env.update(PATH="/usr/bin:/bin", CODOL_WHISPER_TINY="model.bin")
        result = subprocess.run(["/bin/bash", "-euc", "source ./private_env.sh; /usr/bin/env"],
                                cwd=session.HERE, text=True, capture_output=True, check=True, env=env)
        self.assertNotIn("dummy", result.stdout)
        self.assertIn("CODOL_WHISPER_TINY=model.bin", result.stdout)

    def test_provider_config(self):
        # Exercise the actual relay configuration parser, without opening it.
        for provider in ("openai", "gemini"):
            for personal in (None, "emps_"+"0"*43):
                with patch.dict(os.environ, {}, clear=True), \
                     patch.object(session.relay, "VoiceServer") as server, \
                     patch.object(session.subprocess, "call", return_value=0) as start, \
                     redirect_stdout(io.StringIO()):
                    self.assertEqual(session.session("mock-provider-key", provider, personal), 0)
                    config = server.call_args.args[0]
                    self.assertEqual(config.provider, provider)
                    self.assertEqual(config.empremta_token, personal or "")
                    self.assertNotIn("emps_", str(start.call_args))
                    self.assertNotIn(config.key, str(start.call_args))

    def test_invalid_key_and_personal_server(self):
        with patch.dict(os.environ, {}, clear=True), patch.object(session.relay, "VoiceServer") as server:
            for provider in ("openai", "gemini"):
                with self.assertRaises(ValueError):
                    session.session("emps_"+"0"*43, provider)
            with self.assertRaises(ValueError):
                session.session("mock-provider-key", "gemini", "wrong")
            with patch.dict(os.environ, {"CODOL_EMPREMTA_URL":"https://example.org/mcp"}):
                with self.assertRaises(ValueError):
                    session.session("mock-provider-key", "openai", "emps_"+"0"*43)
            server.assert_not_called()


if __name__ == "__main__":
    unittest.main()
