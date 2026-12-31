"""Test isolated BabyBox provider configurations without opening external sockets."""
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from time import monotonic
import unittest
from unittest.mock import Mock, patch

from agent import Agent, Unavailable
from providers import ai_provider, asr_provider
from test_agent import BASE, ask, say


def response(message):
    result = Mock(status_code=200)
    reason = "tool_calls" if message.get("tool_calls") else "stop"
    result.iter_content.return_value = [json.dumps({"choices":[
        {"message":message, "finish_reason":reason}]}).encode()]
    return result


class ProviderTests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.private = Path(folder.name)
        empty = patch.dict(os.environ, {}, clear=True)
        empty.start()
        self.addCleanup(empty.stop)
        self.post = patch("agent.requests.Session.post", autospec=True,
                          return_value=response(say("好"))).start()
        self.addCleanup(patch.stopall)

    def send(self):
        return Agent(self.private, Mock()).model.respond([], monotonic() + 2)

    def test_first_boot_and_explicit_disable_are_offline(self):
        self.assertEqual((ai_provider(self.private), asr_provider(self.private)), ("off", "off"))
        with self.assertRaises(Unavailable):
            self.send()
        (self.private/"deepseek").write_text("fixture")
        (self.private/"speech").write_text("fixture")
        self.assertEqual((ai_provider(self.private), asr_provider(self.private)), ("deepseek", "off"))
        with patch.dict(os.environ,BABYBOX_ASR="doubao"):
            self.assertEqual(asr_provider(self.private),"doubao")
        os.environ.update(BABYBOX_AI_PROVIDER="off", BABYBOX_ASR="off")
        self.assertEqual((ai_provider(self.private), asr_provider(self.private)), ("off", "off"))
        with self.assertRaises(Unavailable):
            self.send()
        self.post.assert_not_called()

    def test_non_legacy_keys_are_never_auto_selected(self):
        for name in ("openai","qwen","compatible","ollama"):
            (self.private/name).write_text("fixture")
        self.assertEqual(ai_provider(self.private),"off")
        for name in ("BABYBOX_AI_PROVIDER","BABYBOX_ASR"):
            with patch.dict(os.environ, {name:"invalid"}), self.assertRaises(ValueError):
                (ai_provider if name.endswith("PROVIDER") else asr_provider)(self.private)

    def test_slow_connection_stays_inside_the_turn_budget(self):
        from agent import ChatModel, MAX_SECONDS
        (self.private/"deepseek").write_text("fixture")
        chat = ChatModel(self.private)
        self.assertEqual(MAX_SECONDS, 12)
        chat.respond([], monotonic()+MAX_SECONDS)
        timeout = self.post.call_args.kwargs["timeout"]
        self.assertGreater(timeout.connect_timeout, 2)
        self.assertLessEqual(timeout.total, MAX_SECONDS)
        chat.respond([], monotonic()+.5)
        self.assertLessEqual(self.post.call_args.kwargs["timeout"].connect_timeout, .5)

    def test_transport_dialects_and_key_isolation(self):
        for name, endpoint, model in (
            ("deepseek","https://api.deepseek.com/chat/completions","deepseek-flash"),
            ("openai","https://api.openai.com/v1/chat/completions","gpt-4.1-mini"),
            ("qwen","https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions","qwen-plus"),
            ("ollama","http://127.0.0.1:11434/v1/chat/completions","qwen2.5:7b")):
            with self.subTest(name=name), patch.dict(os.environ, BABYBOX_AI_PROVIDER=name):
                if name!="ollama":
                    (self.private/name).write_text("fixture-"+name)
                self.assertEqual(self.send(),say("好"))
                args = self.post.call_args
                self.assertEqual(args.args[1],endpoint)
                self.assertFalse(args.args[0].trust_env)
                self.assertFalse(args.kwargs["allow_redirects"])
                self.assertLessEqual(args.kwargs["timeout"].total,2)
                headers = args.kwargs["headers"]
                self.assertEqual(headers.get("Authorization"),None if name=="ollama" else "Bearer fixture-"+name)
                body = args.kwargs["json"]
                self.assertNotIn("fixture",str(body))
                self.assertEqual(body["model"],model)
                self.assertTrue(body["tools"])
                self.assertEqual("thinking" in body,name=="deepseek")
                self.assertEqual("enable_thinking" in body,name=="qwen")
                self.assertEqual("max_completion_tokens" in body,name=="openai")

    def test_provider_failure_does_not_fall_back_to_legacy(self):
        (self.private/"deepseek").write_text("legacy")
        with patch.dict(os.environ, BABYBOX_AI_PROVIDER="qwen"):
            with self.assertRaises(Unavailable):
                self.send()
            self.post.assert_not_called()
            (self.private/"qwen").write_text("fixture")
            self.post.return_value.status_code=302
            with self.assertRaises(Unavailable):
                self.send()
            self.post.assert_called_once()
            self.assertNotIn("legacy",str(self.post.call_args))

    def test_local_or_custom_compatible_server(self):
        for base in ("http://ollama:11434/v1","http://host.docker.internal:11434/v1",
                     "http://192.168.1.8:1234/v1","http://[::1]:11434/v1",
                     "https://models.example.org/openai/v1"):
            with self.subTest(base=base), patch.dict(os.environ, BABYBOX_AI_PROVIDER="compatible",
                    BABYBOX_AI_BASE_URL=base+"/", BABYBOX_AI_MODEL="custom/model:local"):
                if base.startswith("https"):
                    (self.private/"compatible").write_text("fixture")
                self.send()
                self.assertEqual(self.post.call_args.args[1],base+"/chat/completions")
                self.assertEqual(self.post.call_args.kwargs["json"]["model"],"custom/model:local")

    def test_broken_provider_configuration_and_urls_fail_closed(self):
        for url in ("", "file:///private","http://example.org/v1", "http://169.254.169.254/",
                    "http://127.0.0.1:0", "https://example.org:65536/v1",
                    "https://key@evil.org/v1", "https://a.org/v1?api_key=bad",
                    "https://a.org/v1#frag","https://a.org/../chat", "https://bad host/v1",
                    "https://a.org/chat/completions","https://example.org/\n"):
            with self.subTest(url=url), patch.dict(os.environ, BABYBOX_AI_PROVIDER="compatible",
                    BABYBOX_AI_MODEL="local", BABYBOX_AI_BASE_URL=url):
                with self.assertRaises(ValueError):
                    self.send()
        with patch.dict(os.environ, BABYBOX_AI_PROVIDER="compatible", BABYBOX_AI_BASE_URL="https://a.org/v1"):
            with self.assertRaises(ValueError):
                self.send()
        with patch.dict(os.environ, BABYBOX_AI_PROVIDER="openai", BABYBOX_AI_MODEL="bad\nmodel"):
            with self.assertRaises(ValueError):
                self.send()
        self.post.assert_not_called()

    def test_custom_tool_flow_preserves_consent(self):
        os.environ["BABYBOX_AI_PROVIDER"]="ollama"
        self.post.side_effect = [response(ask("device_control",operation="record")),response(say("好的"))]
        self.assertEqual(Agent(self.private,Mock(root=self.private)).turn(b"toy", BASE)["action"], 0)
        self.assertEqual(self.post.call_count,2)
        self.assertEqual(self.post.call_args.kwargs["json"]["messages"][-1]["role"],"tool")

    def test_secret_errors_sanitized(self):
        os.environ["BABYBOX_AI_PROVIDER"]="openai"
        for token in ("","bad token","a"*513):
            (self.private/"openai").write_text(token)
            with self.assertRaises(Unavailable):
                self.send()
        self.post.assert_not_called()


class LocalEndpointTests(unittest.TestCase):
    def test_local_http_completions_real_transport(self):
        from http.server import BaseHTTPRequestHandler, HTTPServer
        from threading import Thread

        requests = []

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def do_POST(self):
                payload = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                requests.append((self.path, self.headers.get("Authorization"), payload))
                data = json.dumps({"choices": [{"message":say("你好"),"finish_reason":"stop"}]}).encode()
                self.send_response(200)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

        with TemporaryDirectory() as folder, HTTPServer(("127.0.0.1", 0), Handler) as server:
            worker = Thread(target=server.serve_forever, daemon=True)
            worker.start()
            try:
                base = f"http://127.0.0.1:{server.server_port}/v1"
                with patch.dict(os.environ, BABYBOX_AI_PROVIDER="compatible",
                                BABYBOX_AI_MODEL="custom:test", BABYBOX_AI_BASE_URL=base):
                    endpoint = Agent(Path(folder), Mock(root=Path(folder)))
                    self.assertEqual(endpoint.turn(b"toy", BASE)["answer"], "你好")
                self.assertEqual(len(requests), 1)
                path, auth, data = requests[0]
                self.assertEqual(path, "/v1/chat/completions")
                self.assertIsNone(auth)
                self.assertEqual(data["model"], "custom:test")
                self.assertNotIn(BASE["session"], json.dumps(data))
            finally:
                server.shutdown()
                worker.join(timeout=1)
