"""No sockets, recordings, real credentials or paid requests."""
from contextlib import redirect_stdout
import io
import os
import subprocess
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import session


class TestSession(unittest.TestCase):
    def test_isolation_and_shutdown(self):
        tokens = set()
        inherited = {"OPENAI_API_KEY": "stale-provider", "GEMINI_API_KEY": "stale-other",
                     "CODOL_TOKEN": "stale-local", "CODOL_EMPREMTA_TOKEN": "stale-private",
                     "CODOL_PERSONAL": "1", "CODOL_PROVIDER": "other", "CODOL_PORT": "8788",
                     "CODOL_TIMEOUT": "39", "CODOL_MODEL": "fake-model", "CODOL_TTS_MODEL": "fake-tts",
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
