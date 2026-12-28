"""No sockets, recordings, real credentials or paid requests."""
import os
import unittest
from unittest.mock import patch
import session


class TestSession(unittest.TestCase):
    def test_isolation_and_shutdown(self):
        tokens = set()
        for return_code in [0, 1]:
            with patch.dict(os.environ, {"OPENAI_API_KEY": "dummy", "CODOL_TOKEN": "stale",
                                         "CODOL_PORT": "8788"}, clear=True), \
                 patch.object(session.relay, "VoiceServer") as server, \
                 patch.object(session.subprocess, "call", return_value=return_code) as start:
                self.assertEqual(session.session("mock-provider-key"), return_code)
                config = server.call_args.args[0]
                env = start.call_args.kwargs["env"]
                self.assertNotIn("OPENAI_API_KEY", env)
                self.assertNotIn(config.key, str(start.call_args))
                self.assertEqual(env["CODOL_TOKEN"], config.token)
                self.assertNotEqual(config.token, "stale")
                self.assertEqual(env["CODOL_PORT"], "8788")
                tokens.add(config.token)
                server.return_value.__enter__.return_value.shutdown.assert_called_once()
        self.assertEqual(len(tokens), 2)

    def test_cancel_before_start(self):
        with patch.object(session.sys.stdin, "isatty", return_value=True), \
             patch.object(session.getpass, "getpass", return_value=""), \
             patch.object(session.relay, "VoiceServer") as server:
            self.assertEqual(session.main(), 0)
            server.assert_not_called()


if __name__ == "__main__":
    unittest.main()
