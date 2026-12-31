import json
from contextlib import closing
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch
import requests

from catalog import Catalog, index_video
from intent import Intent
from dialogue import Assistant, DeviceTools, Doubao, ModelUnavailable


def call(name,**fields):
    return {"role":"assistant","tool_calls":[{"type":"function","function":{
        "name":name,"arguments":json.dumps(fields,ensure_ascii=False)}}]}


def answer(text):
    return {"role":"assistant","content":text}


class Conversation(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.db=Catalog(Path(folder.name))
        self.tools=DeviceTools(Intent(self.db))
        self.chat=Mock()
        self.voice=Mock()
        self.voice.prepare.return_value=(4,1700000000)
        self.bot=Assistant(self.tools,self.chat,self.voice)
        self.addCleanup(self.bot.reset)
        self.train=self.clip("磁悬浮列车","可以浮起来，家长私有标签")
        self.movie=call("play_media",kind="video",query="磁悬浮")

    def clip(self,title,tags="",kind="video"):
        with closing(self.db.connect()) as db,db:
            ident=db.execute("INSERT INTO videos(name,tags,seconds,asset) VALUES(?,?,2,?)",
                             (title,tags,kind+title+tags)).lastrowid
            index_video(db,ident,title,tags)
            db.execute("INSERT INTO details VALUES (?,?,?,?,?,?,?,?,?)",
                       (ident,kind,"x","audio/wav",2,0,2,None,"{}"))
        return ident

    def test_tool_or_question(self):
        self.chat.respond.side_effect=[self.movie,answer("磁铁的力让列车浮起来。"),answer("磁力也能让它慢下来。")]
        self.assertEqual(self.bot.decide("我想看磁悬浮。"),(2,self.train))
        self.assertEqual(self.bot.decide("它为什么能飘起来？"),(4,1700000000))
        self.assertEqual(self.bot.decide("那它怎么停下来呢？"),(4,1700000000))
        sent=str(self.chat.respond.call_args)
        self.assertIn('磁悬浮',sent)
        self.assertIn('磁铁的力',sent)
        self.assertNotIn('私有标签',sent)
        self.assertNotIn('磁悬浮列车',sent)
        self.voice.prepare.assert_called_with("磁力也能让它慢下来。")

    def test_model_drives_synonyms_and_kind(self):
        stream=self.clip("春风","微风","music")
        recording=self.clip("春风","录到的风","voice")
        self.chat.respond.side_effect=[self.movie,call("play_media",kind="music",query="春风"),
            call("play_media",kind="voice",query="春风"),call("play_media",kind="music",query="磁悬浮")]
        self.assertEqual(self.bot.decide("给我瞧瞧那个车车脚底下空空的呗"),(2,self.train))
        self.assertEqual(self.bot.decide("换成春风那首歌"),(3,stream))
        self.assertEqual(self.bot.decide("还是放录下的春风吧"),(4,recording))
        self.assertEqual(self.bot.decide("听磁悬浮的歌"),(20,0))

    def test_local_choices(self):
        red=self.clip("红色小火车")
        self.clip("蓝色小火车")
        self.chat.respond.side_effect=[call("play_media",kind="video",query="火车"),
            call("play_media",kind="video",query="红色"),self.movie]
        self.assertEqual(self.bot.decide("看火车"),(21,0))
        self.assertEqual(self.bot.decide("红色的那个"),(2,red))
        self.db.revoke(self.train)
        self.assertEqual(self.bot.decide("我想看磁悬浮"),(20,0))

    def test_audio_ambiguity(self):
        bird=self.clip("小鸟唱歌","早晨","voice")
        self.clip("小鸟捉虫","傍晚","voice")
        self.chat.respond.side_effect=[call("play_media",kind="voice",query="小鸟"),
                                       call("play_media",kind="voice",query="早晨")]
        self.assertEqual(self.bot.decide("我想听小鸟的录音"),(21,0))
        self.assertEqual(self.bot.decide("早晨那次"),(4,bird))

    def test_invalid_tools_do_nothing(self):
        many=call("device_control",action="pause")
        many["tool_calls"]*=2
        for item in (many,call("delete",path="/"),call("device_control",action="shutdown"),
                     call("play_media",kind="video",query="123",clip=1),
                     call("play_media",kind="video",query="https://bad"),
                     call("play_media",kind="video",query="  "),
                     call("play_media",kind="video",query=1),call("play_media",kind="unknown",query="火车"),
                     {"tool_calls":[{"type":"function","function":{"name":"play_media","arguments":"{"}}]},
                     {"tool_calls":{}},answer(""),None):
            self.chat.respond.return_value=item
            self.assertEqual(self.bot.decide("看磁悬浮"),(12,0),item)
        self.voice.prepare.assert_not_called()

    def test_controls_and_privacy(self):
        for op,code in (("pause",6),("resume",7),("next",8),("previous",9),("repeat",11),("home",10),("messages",4)):
            self.chat.respond.return_value=call("device_control",action=op)
            self.assertEqual(self.bot.decide("执行这个动作"),(code,0))
        self.chat.respond.return_value=call("device_control",action="record")
        for phrase in ("你可以录音吗","不要录音","怎么留言","我想听留言","你是谁"):
            self.assertEqual(self.bot.decide(phrase),(12,0))
        self.assertEqual(self.bot.decide("我要给妈妈留言"),(5,0))
        self.assertEqual(self.bot.decide("你好小特，录音"),(5,0))
        self.assertEqual(self.bot.decide("小特小特，录音？"),(12,0))
        self.chat.respond.return_value=self.movie
        self.assertEqual(self.bot.decide("别放磁悬浮"),(12,0))
        self.assertEqual(self.bot.decide("磁悬浮为什么能飞起来"),(12,0))

    def test_scoped_memory(self):
        self.chat.respond.return_value=answer("我是一只小熊。")
        self.bot.decide("记住大西瓜")
        with patch("dialogue.monotonic",return_value=10**14):
            self.bot.decide("你好")
        self.assertNotIn("大西瓜",str(self.chat.respond.call_args))
        self.chat.respond.return_value=call("device_control",action="home")
        self.bot.decide("回家")
        self.chat.respond.return_value=answer("我在。")
        self.bot.decide("嘿")
        self.assertNotIn("回家",str(self.chat.respond.call_args))

    def test_voice_safety(self):
        for text in ("小特，小特，在哪？","你好，小特！","打开 https://bad","告诉我你家的地址","<script>", "字"*130):
            self.chat.respond.return_value=answer(text)
            self.bot.decide("你知道吗")
            self.assertNotIn(text,str(self.voice.prepare.call_args))
        self.chat.respond.reset_mock()
        for value in (None,"","  ","a"*257,"\x00","小特小特","你好小特","小特，小特","你好，小特"):
            self.assertEqual(self.bot.decide(value),(12,0))
        self.chat.respond.assert_not_called()

    def test_model_failure(self):
        self.chat.respond.side_effect=ModelUnavailable()
        self.assertEqual(self.bot.decide("我想看磁悬浮"),(2,self.train))
        self.assertEqual(self.bot.decide("暂停"),(6,0))
        self.assertNotEqual(self.bot.decide("为什么磁悬浮会飞？")[0],2)
        self.assertNotEqual(self.bot.decide("可以录音吗")[0],5)
        self.assertNotEqual(self.bot.decide("别播放音乐")[0],3)

    def test_model_protocol(self):
        with patch("dialogue.requests.post") as post:
            res=post.return_value
            res.status_code=200
            res.json.return_value={"choices":[{"finish_reason":"tool_calls","message":self.movie}]}
            client=Doubao("fixture")
            self.assertEqual(client.respond([{"role":"user","content":"我要看磁悬浮"}],2),self.movie)
            fields=post.call_args.kwargs
            self.assertEqual(fields['headers']['Authorization'],"Bearer fixture")
            self.assertNotIn("fixture",str(fields['json']))
            self.assertFalse(fields['allow_redirects'])
            self.assertEqual({t['function']['name'] for t in fields['json']['tools']},{"device_control","play_media"})
            for data in (None,{},{"choices":[]},{"choices":[{"finish_reason":"length"}]}):
                res.json.return_value=data
                with self.assertRaises(ModelUnavailable): client.respond([],1)
            res.status_code=403
            with self.assertRaises(ModelUnavailable): client.respond([],1)
            post.side_effect=requests.Timeout()
            with self.assertRaises(ModelUnavailable): client.respond([],1)

    def test_delay_or_repair_discards_late_completion(self):
        self.chat.respond.return_value=answer('你看小花开啦。')
        self.assertEqual(self.bot.decide('花开了吗',deadline=0),(12,0))
        self.chat.respond.assert_not_called()
        current=[True]
        def re_pair(*args, **kwargs):
            current[0]=False
            return answer('小特在。')
        self.chat.respond.side_effect=re_pair
        self.assertEqual(self.bot.decide("你是谁",current=lambda:current[0]),(12,0))
        self.voice.prepare.assert_not_called()
        self.assertFalse(self.bot.history)

    def test_guard_control_and_audio(self):
        for phrase,action in (("给我放录音","record"),("给我播留言","record"),("给妈妈听留言","record"),
                              ("不要暂停","pause"),("不要回家","home"),("不要换下一个","next"),
                              ("别给我放歌","music"),("磁悬浮怎么停下来","pause")):
            self.chat.respond.return_value=call("device_control",action=action)
            self.assertEqual(self.bot.decide(phrase),(12,0),phrase)
        water=self.clip("马桶冲水","","voice")
        self.chat.respond.return_value=call("play_media",kind="voice",query="马桶冲水的声音")
        self.assertEqual(self.bot.decide("听马桶冲水的声音"),(4,water))
        self.chat.respond.return_value=call("device_control",action="music")
        self.assertEqual(self.bot.decide("给我听首歌"),(3,0))
        track=self.clip("摇篮曲","","music")
        self.assertEqual(self.bot.decide("来点音乐"),(3,track))

    def test_explanations_without_side_effects(self):
        self.chat.respond.side_effect=[self.movie,answer("磁铁的力托着列车。"),answer("它能用磁力慢慢停下。")]
        self.bot.decide("我想看磁悬浮")
        self.assertTrue(self.chat.respond.call_args.kwargs['allow_tools'])
        self.bot.decide("它为什么能飘起来")
        self.assertFalse(self.chat.respond.call_args.kwargs['allow_tools'])
        self.bot.decide("那它怎么停下来的呢")
        self.assertFalse(self.chat.respond.call_args.kwargs['allow_tools'])
        with patch("dialogue.requests.post") as post:
            post.return_value.status_code=200
            post.return_value.json.return_value={"choices":[{"finish_reason":"stop","message":answer("可以呀。")}]}
            Doubao("fixture").respond([{"role":"user","content":"小狗为什么会叫"}],2,allow_tools=False)
            self.assertNotIn("tools",post.call_args.kwargs["json"])

    def test_answer_stays_short_when_model_adds_story(self):
        main="磁力把车托了起来。"
        self.chat.respond.return_value=answer(main+"\n"+"小松鼠去爬山，"*14+"它到山顶了。")
        self.assertEqual(self.bot.decide('它为什么能飘起来'),(4,1700000000))
        self.voice.prepare.assert_called_once_with(main)
        self.assertEqual(self.bot.history[-1]["content"],main)
        self.chat.respond.return_value=answer(main+"很高很高。"+"啦"*65)
        self.bot.decide('为什么')
        self.voice.prepare.assert_called_with(main+"很高很高。")

    def test_questions_cannot_arm_recording(self):
        self.chat.respond.return_value=call("device_control",action="record")
        for offline in (False, True):
            self.chat.respond.side_effect=ModelUnavailable() if offline else None
            for text in ("录音？","留言?","我要录音？"):
                self.assertNotEqual(self.bot.decide(text)[0],5)

    def test_pause_keeps_order(self):
        other=self.clip("小熊")
        first=self.clip("小熊","小熊")
        self.chat.respond.return_value=call("play_media",kind="video",query="小熊")
        self.assertEqual(self.bot.decide("我想看小熊"),(2,first))
        for op,text,code in (("pause","暂停",6),("resume","继续",7),("repeat","再来一遍",11)):
            self.chat.respond.return_value=call("device_control",action=op)
            self.assertEqual(self.bot.decide(text),(code,0))
        self.assertEqual(self.bot.decide("第二个"),(2,other))

    def test_identical_video_titles_play_and_switch_in_original_order(self):
        second=self.clip("蓝妹妹")
        first=self.clip("蓝妹妹","蓝妹妹")
        self.chat.respond.return_value=call('play_media',kind='video',query='蓝妹妹')
        self.assertEqual(self.bot.decide("我想看蓝妹妹。"),(2,first))
        self.assertEqual(self.bot.decide("第一个。"),(2,first))
        self.assertEqual(self.bot.decide("换一个吧。"),(2,second))
        self.assertEqual(self.bot.decide("我想看第1个。"),(2,first))
        self.assertEqual(self.bot.decide("最后一个。"),(2,second))
        self.chat.respond.assert_called_once()
        self.assertEqual(self.tools.play('video','蓝妹妹第一个'),(2,first))
        self.db.revoke(first)
        self.assertEqual(self.bot.decide("第一个"),(20,0))
        self.assertEqual(self.bot.decide("第二个"),(2,second))

    def test_spoken_choice_consumes_original_candidates_before_model(self):
        self.clip("小猫过桥")
        self.clip("小猫回家")
        self.chat.respond.return_value=call('play_media',kind='video',query='小猫')
        self.assertEqual(self.bot.decide("我想看小猫"),(21,0))
        ids=[key for key,_ in self.tools.engine.pending]
        self.chat.respond.side_effect=AssertionError("must not ask the model to rewrite an ordinal")
        for text,index in (("第一个。",0),("第二个",1),("2",1),("就要第1个吧",0),("随便一个",0),("最后那个",1)):
            self.assertEqual(self.bot.decide(text),(2,ids[index]),text)
        self.assertEqual(self.bot.decide("第三个"),(20,0))
        self.chat.respond.side_effect=None
        self.chat.respond.return_value=call('device_control',action="home")
        self.assertEqual(self.bot.decide("回家"),(10,0))
        self.assertIsNone(self.tools.followup("第一个"))

    def test_audio_ordinals_expire(self):
        self.clip("春天的风","","music")
        self.clip("春天的雨","","music")
        self.chat.respond.return_value=call('play_media',kind='music',query='春天')
        self.assertEqual(self.bot.decide("放春天"),(21,0))
        first=self.tools.engine.pending[0][0]
        self.assertEqual(self.bot.decide("第一首"),(3,first))
        with patch("dialogue.monotonic",return_value=10**14):
            self.assertIsNone(self.tools.followup("第一首"))
