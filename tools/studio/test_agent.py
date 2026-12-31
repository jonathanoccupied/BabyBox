"""All model responses are scripted. No vendor access, key or family data."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from threading import Event
import json
import socket
import tempfile
from time import monotonic
import unittest
from unittest.mock import Mock, patch

from catalog import Catalog
from agent import Agent, DeepSeek, Unavailable, validate

BASE = dict(text="为什么下雨", screen=0, volume=50, recordings=2, online=True, uptime=83,
            current=0, session="1a"*8)


def say(content):
    return {"role": "assistant", "content": content}


def ask(name, **kwargs):
    return dict(say(None), tool_calls=[{"id": "call_1", "type": "function",
        "function": {"name": name, "arguments": json.dumps(kwargs, ensure_ascii=False)}}])


def action(code, clip=0):
    return dict(action=code, clip=clip, answer="")


class TurnTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.model = Mock()
        self.catalog = Catalog(self.root)
        self.agent = Agent(self.root, self.catalog, model=self.model)

    def turn(self, text, *replies, owner=b"toy", **state):
        self.model.respond.reset_mock()
        self.model.respond.side_effect = replies
        return self.agent.turn(owner, {**BASE, "text": text, **state})

    def sent(self, index=-1):
        return self.model.respond.call_args_list[index].args[0]

    def test_assistant_address_does_not_authorize_recording_or_replay_wake_words(self):
        record = ask("device_control", operation="record")
        for greeting in ("小特小特", "你好小特", "小特，小特", "你好，小特"):
            with self.subTest(greeting=greeting):
                self.assertEqual(self.turn(greeting+"，请录音", record), action(5))
                denied = self.turn(greeting+"，别录音", record, say("好的。"))
                self.assertEqual(denied["action"], 0)
                denied = self.turn(greeting+"，录音？", record, say("要录音吗？"))
                self.assertEqual(denied["action"], 0)
                with self.assertRaises(Unavailable):
                    self.turn("你是谁", say(greeting+"。"))
        self.assertEqual(self.turn("你是谁", say("我是小特。"))["answer"], "我是小特。")
        self.assertIn("你是小特", self.sent()[0]["content"])

    def test_raw_chat_context_expiry_and_isolation(self):
        q = "天空为什么是蓝色"
        result = self.turn(q, say("空气把蓝光散开了。"))
        self.assertEqual(result, dict(action=0, clip=0, answer="空气把蓝光散开了。"))
        self.turn("再说说", say("好呀"))
        self.assertIn(q, str(self.sent()))
        self.turn("会变吗", say("会的"), session="b"*16)
        self.assertNotIn(q, str(self.sent()))
        self.turn("风呢", say("风吹起来"), owner=b"new", session="b"*16)
        self.assertNotIn("会变吗", str(self.sent()))
        with patch("agent.monotonic", return_value=monotonic()+100):
            self.turn("你好", say("好"), owner=b"new", session="b"*16)
            self.assertNotIn("风呢", str(self.sent()))

    def test_information_round_trip(self):
        out = self.turn("我还有几条留言", ask("device_status"), say("有两条留言。"))
        self.assertEqual(out["answer"], "有两条留言。")
        self.assertEqual(self.sent()[-1]["tool_call_id"], "call_1")
        self.assertEqual(json.loads(self.sent()[-1]["content"])["recordings"], 2)
        self.assertNotIn(BASE["session"], str(self.sent()))
        self.assertNotIn("toy", self.sent()[-1]["content"])

    def test_menu_volume_local_and_controls(self):
        for kind, request, code in [("video","打开视频列表",22),("music","打开音乐",24),
                                    ("voice","进语音列表",25),("image","打开相册",26),("home","回家",10)]:
            self.assertEqual(self.turn(request, ask("open_menu", menu=kind)), action(code))
        for code, sub, text in [(5,"record","帮我录一段语音"), (6,"pause","停一下"), (7,"resume","继续播放"),
                                (8,"next","下一首"),(9,"previous","上一个"),(10,"home","回到首页"),(11,"repeat","再听一次")]:
            self.assertEqual(self.turn(text, ask("device_control", operation=sub)), action(code))
        self.assertEqual(self.turn("把音量调到30", ask("set_volume", value=30)), action(27,30))
        self.assertEqual(self.turn("听我的第二条留言", ask("play_recording", number=2)), action(4, 0x80000002))

    def test_side_effects_require_consent(self):
        for text, call in [("你会录音吗", ask("device_control", operation="record")),
                           ("我想听录音", ask("device_control", operation="record")),
                           ("不要留言", ask("device_control", operation="record")),
                           ("给我讲故事", ask("set_volume", value=85)),
                           ("不要调音量", ask("set_volume", value=85)),
                           ("调音量到99", ask("set_volume", value=99)),
                           ("听第十条留言", ask("play_recording", number=10)),
                           ("讲讲蓝天", ask("open_menu", menu="music")),
                           ("不想播歌", ask("play_media", kind="music", id=1)),
                           ("大声一点", ask("set_volume", value=False)),
                           ("大声一点", ask("set_volume", value=30)),
                           ("音量是多少", ask("set_volume", value=80)),
                           ("调音量到20", ask("set_volume", value=85)),
                           ("天要下雨啦", ask("device_control", operation="next")),
                           ("我的上一条留言是啥", ask("device_control", operation="previous")),
                           ("你要给我什么礼物", ask("device_control", operation="record")),
                           ("回家", ask("device_control", operation="home", destination="xxx")),
                           ("回答我", ask("unknown_tool"))]:
            with self.subTest(text):
                out = self.turn(text, call, say("你想做什么？"))
                self.assertEqual(out["answer"], "你想做什么？")
        bad = ask("device_control", operation="record")
        bad["tool_calls"].append(ask("device_control", operation="pause")["tool_calls"][0])
        bad["tool_calls"][1]["id"] = "call_2"
        self.assertEqual(self.turn("我要录音", bad, say("再说一次"))["action"], 0)

    def test_authorized_search_play_and_clarification(self):
        rows = [dict(id=i, name="列车"+str(i), kind=2, asset="x"*32, tags="private") for i in range(1,10)]
        with patch.object(self.catalog, "sync_snapshot", return_value=rows) as snapshot, \
                patch.object(self.catalog, "search", return_value=rows):
            query = ask("search_media", kind="video", query="列车")
            play = ask("play_media", kind="video", id=2)
            self.assertEqual(self.turn("列车有哪些", query, say("有几列。"))["answer"], "有几列。")
            tool = self.sent()[-1]["content"]
            self.assertNotIn("private", tool)
            self.assertNotIn("列车9", tool)
            self.assertNotIn("xxxxxxxx", tool)
            self.assertIn("列车2", tool)

            self.assertEqual(self.turn("第二个", play), action(2,2))
            self.assertEqual(self.turn("我想看列车二", query, play), action(2,2))
            snapshot.return_value = []
            self.assertEqual(self.turn("播放列车", play, say("没找到。"))["action"], 0)
            for name, kind, code in (("歌","music",3),("录音","voice",4),("照片","image",23)):
                snapshot.return_value = [dict(rows[0], kind=code)]
                self.assertEqual(self.turn("播放"+name, ask("list_media",kind=kind),
                                             ask("play_media", kind=kind,id=1)), action(code,1))

    def test_play_blue_sister_from_all_matching_videos_without_a_second_completion(self):
        videos=[dict(id=i, name=f"复兴号CR300AF-蓝妹妹{i:02d}",kind=2,asset=str(i)*32,tags="")
                for i in range(1,9)]
        rows=[*videos,dict(videos[0],id=9,kind=3),dict(videos[0],id=10,name="红妹妹")]
        with patch.object(self.catalog,"sync_snapshot",return_value=rows), \
                patch("agent_tools.random.choice",side_effect=lambda seq:seq[-1]) as choose:
            for call in (ask("play_video",query="蓝妹妹"),ask("search_media",kind="video",query="蓝妹妹")):
                self.assertEqual(self.turn("我想看蓝妹妹。",call),action(2,8))
                self.assertEqual(len(choose.call_args.args[0]),8)
                self.assertEqual(self.model.respond.call_count,1)
            self.assertEqual(self.turn("我想看蓝妹妹02",ask("play_video",query="蓝妹妹")),action(2,2))
            self.assertEqual(self.turn("我想看蓝妹妹第二个",ask("play_video",query="蓝妹妹")),action(2,2))
            self.assertEqual(self.turn("播放视频",ask("play_video",query="视频")),action(2,10))
            self.assertEqual(self.turn("播放复兴号CR300AF蓝妹妹01",ask("play_video",query="复兴号")),action(2,1))
            self.assertEqual(choose.call_count,3)

    def test_spoken_clarification_on_a_matching_video_retries_tool_only_once(self):
        rows=[dict(id=i,name="蓝妹妹"+str(i),kind=2,asset="1"*32) for i in range(1,4)]
        with patch.object(self.catalog,"sync_snapshot",return_value=rows):
            reply = self.turn("我想看蓝妹妹",say("选哪个呀？"),ask("play_video",query="蓝妹妹"))
            self.assertEqual(reply["action"],2)
            self.assertIn(reply["clip"],(1,2,3))
            self.assertEqual(self.model.respond.call_count,2)
            reply = self.turn("有哪些蓝妹妹的视频",say("有三个呢。"))
            self.assertEqual(reply["action"],0)
            self.assertEqual(self.model.respond.call_count,1)

    def test_video_ordinal_honors_list_order_and_asset_revision(self):
        rows=[dict(id=i,name=f"蓝妹妹{i}",kind=2,asset=str(i)*32) for i in [1,2,3]]
        with patch.object(self.catalog,"sync_snapshot",return_value=rows) as snapshot, \
                patch.object(self.catalog,"search",return_value=list(reversed(rows))):
            query=ask("search_media",kind="video",query="蓝妹妹")
            self.turn("有哪些蓝妹妹的视频",query,say("有三条。"))
            self.assertEqual(self.turn("我想看第一个",ask("play_video",query="蓝妹妹")),action(2,3))
            snapshot.return_value=[dict(row,asset="0"*32) for row in rows]
            self.assertEqual(self.turn("我想看第一个",ask("play_video",query="蓝妹妹"),say("换片了"))["action"],0)

    def test_video_random_requires_matching_request_and_active_public_asset(self):
        rows=[dict(id=8,name="蓝妹妹",kind=2,asset="3"*32,tags="动车")]
        call=ask("play_video",query="蓝妹妹")
        with patch.object(self.catalog,"sync_snapshot",return_value=rows) as visible:
            self.assertEqual(self.turn("我想看动车",ask("play_video",query="动车")),action(2,8))
            for text in ("有哪些蓝妹妹的视频","有几个蓝妹妹","不要播放蓝妹妹","如果我想看蓝妹妹",
                         "我想看蓝妹妹的列表","打开视频菜单","蓝妹妹是什么","我想看红妹妹",
                         "我想看蓝妹妹第二个","你会播放蓝妹妹吗？","我想听蓝妹妹","播放蓝妹妹的音乐"):
                with self.subTest(text=text):
                    self.assertEqual(self.turn(text,call,say("好呀"))["action"],0)
            self.assertEqual(self.turn("我想看恐龙",ask("play_video",query="视频"),say("没有"))["action"],0)
            visible.return_value=[]
            self.assertEqual(self.turn("我想看蓝妹妹",call,say("没有"))["action"],0)

    def test_assistant_address_does_not_select_a_title_or_supply_a_preference(self):
        rows = [dict(id=1, name="小熊", kind=3, asset="1"*32),
                dict(id=2, name="小特", kind=3, asset="2"*32)]
        play = ask("play_media", kind="music", id=1)
        with patch.object(self.catalog, "sync_snapshot", return_value=rows):
            out = self.turn("你好小特，我想听大象", ask("play_media", kind="music", id=2), say("没找到。"))
            self.assertEqual(out["action"], 0)
            self.assertEqual(self.turn("小特小特，我想听小熊", play), action(3, 1))
        create = ask("create_memory", slot="animal", value="小熊")
        self.turn("你好，小特，记住我喜欢小猫", ask("create_memory", slot="animal", value="小特"), say("好的。"))
        self.assertIn("error", self.sent()[-1]["content"])
        self.turn("小特小特，记住我喜欢小熊", create, say("好的。"))
        self.assertTrue(json.loads(self.sent()[-1]["content"])["ok"])
        self.turn("小特，忘记我喜欢的颜色", ask("delete_memory", slot="animal"), say("好。"))
        self.assertIn("error", self.sent()[-1]["content"])

    def test_memory_consent_ownership_restart_update_and_deletion(self):
        create = ask("create_memory", slot="color", value="蓝色")
        search = ask("search_memory", slot="color")
        update = ask("update_memory", slot="color", value="红色")
        delete = ask("delete_memory", slot="color")
        self.turn("记住我最喜欢蓝色", create, say("好呀。"))
        self.assertTrue(json.loads(self.sent()[-1]["content"])["ok"])
        self.agent = Agent(self.root, self.catalog, model=self.model)
        self.turn("我喜欢什么颜色", search, say("蓝色"), owner=b"other")
        self.assertNotIn("蓝色", self.sent()[-1]["content"])
        self.turn("我喜欢什么颜色", search, say("蓝色"))
        self.assertIn("蓝色", self.sent()[-1]["content"])
        self.turn("帮我把喜欢的颜色改成红色", update, say("好。"))
        self.turn("我喜欢什么颜色", search, say("红色"))
        self.assertIn("红色", self.sent()[-1]["content"])
        self.turn("忘记我喜欢的颜色", delete, say("好的。"))
        self.turn("我喜欢什么颜色", search, say("我不知道"))
        self.assertNotIn("红色", str(self.sent()))

    def test_reject_memory_write_or_leak(self):
        for text, value in [("我喜欢蓝色","蓝色"),("别记住我喜欢蓝色","蓝色"),
                            ("记住我喜欢猫","兔子"),("记住我喜欢蓝色吗？","蓝色")]:
            self.turn(text, ask("create_memory",slot="color",value=value), say("没记。"))
            self.assertIn("error", self.sent()[-1]["content"])
        for text in ("记住我的密码是abcd", "我家地址是上海路", "我叫小明", "手机号是一三八零零零零零零零零"):
            self.turn(text, say("xx"))
            self.model.respond.assert_not_called()

    def test_memory_staged_and_isolated_if_model_times_out(self):
        create = ask("create_memory", slot="color", value="红色")
        with self.assertRaises(Unavailable):
            self.turn("请记住我喜欢红色", create, Unavailable())
        self.turn("我喜欢哪种颜色", ask("search_memory", slot="all"), say("我不知道"))
        self.assertEqual(json.loads(self.sent()[-1]["content"]), {"preferences":{}})
        with self.assertRaises(PermissionError):
            self.agent.turn(b"toy", BASE, authorized=lambda:False)

    def test_private_child_information_not_forwarded(self):
        for text in ("我在阳光幼儿园上大班", "我家门牌是和平路三号", "我的生日是五月四号",
                     "我在实验小学上学","我的班主任是张老师","我爸爸叫张三","我今年三岁"):
            with self.subTest(text):
                self.turn(text, say("嗯"))
                self.model.respond.assert_not_called()
        self.assertEqual(self.turn("给我讲个小狗过生日的故事", say("小狗有个蛋糕。"))["answer"], "小狗有个蛋糕。")

    def test_negation_cannot_wipe_memory(self):
        self.turn("记住我喜欢红色",ask("create_memory", slot="color", value="红色"),say("好"))
        for text in ("别忘记我喜欢的颜色","别忘了我喜欢的颜色","不要删掉我喜欢的颜色","千万不要忘记红色",
                     "我没让你删除红色", "不准忘掉红色", "如果忘记红色怎么办", "他说删除红色"):
            with self.subTest(text):
                self.turn(text, ask("delete_memory",slot="color"), say("好"))
                self.assertIn("error", self.sent()[-1]["content"])
        self.turn("我喜欢什么颜色", ask("search_memory",slot="color"), say("红色"))
        self.assertIn("红色", self.sent()[-1]["content"])

    def test_explicit_record_requires_real_tool_in_same_turn(self):
        call = ask("device_control",operation="record")
        result = self.turn("我想录一段话。", say("你确定要开始录音吗？"),call)
        self.assertEqual(result,action(5))
        self.assertIn("device_control", self.sent(0)[0]["content"])
        self.assertEqual(self.turn("确定", call,say("想录音请直接告诉我。"))["action"], 0)
        with self.assertRaises(Unavailable):
            self.turn("确定", say("开始录音了，请说吧！"))
        with self.assertRaises(Unavailable):
            self.turn("我想录一段话",say("好的"),say("开始录音了"))

    def test_volume_direction_and_exact_recording_number(self):
        for text, call in (("音量太大了",ask("set_volume",value=85)),
                           ("音量调到二十",ask("set_volume",value=72)),
                           ("我喜欢大声唱歌",ask("set_volume",value=85)),
                           ("音量小一点",ask("set_volume",value=85)),
                           ("声音太小了",ask("set_volume",value=5)),
                           ("给我听第二条录音",ask("play_recording",number=1)),
                           ("播放第12段留言",ask("play_recording",number=1))):
            self.assertEqual(self.turn(text, call, say("先确认一下。"), recordings=15)["action"],0)
        self.assertEqual(self.turn("听第十二条留言",ask("play_recording",number=12),recordings=14),action(4,0x8000000c))
        self.assertEqual(self.turn("声音太大了",ask("set_volume",value=35)),action(27,35))
        self.assertEqual(self.turn("音量调到三十五",ask("set_volume",value=35)),action(27,35))

    def test_closed_connection_does_not_commit_memory(self):
        from agent import connection_alive
        first, second = socket.socketpair()
        with first, second:
            self.assertTrue(connection_alive(first))
            second.sendall(b"test")
            self.assertTrue(connection_alive(first))
            self.assertEqual(first.recv(4),b"test")
            def model(*args):
                if self.model.respond.call_count==1:
                    return ask("create_memory",slot="color",value="红色")
                second.close()
                self.assertFalse(connection_alive(first))
                return say("好")
            self.model.respond.side_effect=model
            with self.assertRaises(PermissionError):
                self.agent.turn(b"toy",dict(BASE,text="记住我喜欢红色"),authorized=lambda:connection_alive(first))
            self.turn("喜欢什么颜色", ask("search_memory",slot="color"),say("不知道"))
            self.assertNotIn("红色",self.sent()[-1]["content"])

    def test_disconnected_model_does_not_block_another_turn_or_commit(self):
        entered, disconnected, release = Event(), Event(), Event()
        def respond(messages, deadline):
            if messages[-1]["content"] == "第二问":
                return say("这是新回答。")
            if messages[-1]["role"] != "tool":
                return ask("create_memory",slot="color",value="红色")
            entered.set()
            release.wait(2)
            return say("旧回答。")

        self.model.respond.side_effect = respond
        with ThreadPoolExecutor(max_workers=1) as callers:
            old = callers.submit(self.agent.turn, b"toy", dict(BASE,text="记住我喜欢红色"),
                                 authorized=lambda:not disconnected.is_set())
            try:
                self.assertTrue(entered.wait(1))
                with self.assertRaises(Unavailable):
                    self.agent.turn(b"toy", dict(BASE,text="同时问"))
                disconnected.set()
                start = monotonic()
                result = self.agent.turn(b"toy",dict(BASE,text="第二问"))
                self.assertEqual(result["answer"],"这是新回答。")
                self.assertLess(monotonic()-start,.5)
                with self.assertRaises(PermissionError):
                    old.result(timeout=.5)
            finally:
                release.set()
        self.turn("我喜欢什么颜色",ask("search_memory",slot="color"),say("不知道"))
        self.assertNotIn("红色",str(self.sent()))
        self.assertIn("新回答",str(self.sent()))
        self.assertNotIn("旧回答",str(self.sent()))

    def test_overlapping_provider_has_independent_connections(self):
        entered, release, disconnected = Event(), Event(), Event()
        sessions = []
        def response(http, *args, **kwargs):
            sessions.append(http)
            if len(sessions) == 1:
                entered.set()
                release.wait(2)
            reply = Mock(status_code=200)
            reply.iter_content.return_value = [json.dumps({"choices":[{"message":say("好"),"finish_reason":"stop"}]}).encode()]
            return reply
        (self.root/"deepseek").write_text("fixture")
        agent = Agent(self.root,self.catalog)
        with patch("agent.requests.Session.post", autospec=True, side_effect=response), ThreadPoolExecutor(1) as callers:
            old = callers.submit(agent.turn,b"toy",BASE,authorized=lambda:not disconnected.is_set())
            try:
                self.assertTrue(entered.wait(1))
                disconnected.set()
                self.assertEqual(agent.turn(b"toy",BASE)["answer"],"好")
                with self.assertRaises(PermissionError):
                    old.result(timeout=.5)
                self.assertIsNot(sessions[0],sessions[1])
            finally:
                release.set()

    def test_slow_model_deadline_and_backpressure(self):
        release = Event()
        def busy(messages,deadline):
            release.wait(2)
            return say("迟到的回答")
        self.model.respond.side_effect = busy
        start = monotonic()
        try:
            for _ in range(3):
                with self.assertRaises(Unavailable):
                    self.agent.turn(b"toy", BASE, deadline=monotonic()+.08)
            self.assertLess(monotonic()-start,.6)
            self.assertEqual(self.model.respond.call_count,2)
            self.assertEqual(self.agent.history,())
        finally:
            release.set()

    def test_invalid_responses_deadline_and_bounds(self):
        for kw in ({"screen": 8}, {"text": ""}, {"text": "a"*300}, {"recordings":-1}, {"volume":True},
                   {"session":"unknown"}, {"current":0x100000000},{"uptime":-1}, {"online":1},{"unknown":0}):
            with self.assertRaises(ValueError):
                validate({**BASE,**kw})
        with self.assertRaises(Unavailable):
            self.agent.turn(b"toy",BASE, deadline=monotonic()-1)
        with self.assertRaises(Unavailable):
            self.turn("说话", *[ask("device_status")]*8)
        self.assertLessEqual(self.model.respond.call_count,4)
        with self.assertRaises(Unavailable):
            self.turn("想听故事", say("小特小特"))
        self.assertLessEqual(len(self.turn("讲个故事",say("从前有个小公主。"*10))["answer"]),60)

    def test_provider(self):
        provider=DeepSeek(self.root)
        with self.assertRaises(Unavailable):
            provider.respond([], monotonic()+2)
        (self.root/"deepseek").write_text("fixture")
        response = Mock(status_code=200)
        response.iter_content.return_value = [json.dumps({"choices":[{"message":say("好"),"finish_reason":"stop"}]}).encode()]
        with patch.object(provider.http, "post", return_value=response) as post:
            self.assertEqual(provider.respond([],monotonic()+2)["content"],"好")
            self.assertEqual(post.call_args.args[0],"https://api.deepseek.com/chat/completions")
            args=post.call_args.kwargs
            self.assertFalse(args["allow_redirects"])
            self.assertEqual(args["json"]["thinking"],{"type":"disabled"})
            self.assertEqual(args["json"]["tool_choice"],"auto")
            self.assertEqual(args["json"]["model"],"deepseek-flash")
            self.assertNotIn("fixture",str(args["json"]))
            for invalid in ([b"x"*49153], [b"[]"], [b"oops"], [b'{"choices":[{"message":{},"finish_reason":"length"}]}']):
                response.iter_content.return_value = invalid
                with self.assertRaises(Unavailable):
                    provider.respond([],monotonic()+2)
            response.status_code = 401
            with self.assertRaises(Unavailable):
                provider.respond([],monotonic()+2)
