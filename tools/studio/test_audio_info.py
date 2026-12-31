"""Audio card fixtures are synthetic. No live credentials or provider traffic."""
from contextlib import closing
from pathlib import Path
import json
import tempfile
import unittest
from unittest.mock import Mock, patch

from catalog import Catalog, recording_wav


class AudioCards(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.db = Catalog(self.root)
        self.wav = self.root / "fixture.wav"

    def test_trimmed_peaks_duration_and_immutable_cache(self):
        # Negative full scale, silence and positive half scale, with a trimmed lead-in.
        pcm = b"\x77\x77" * 1600 + b"\0\x80" * 4800 + bytes(9600) + b"\0\x40" * 4800
        self.wav.write_bytes(recording_wav(pcm))
        self.db.add(self.wav, "音乐", "", kind="music", start=.1)
        item, = self.db.sync_snapshot()
        expected = dict(ms=900,format="WAV",peaks="ff"*16+"00"*16+"80"*16,text="")
        self.assertEqual(self.db.audio.published(1,item["asset"]), expected)
        with patch("audio_info.waveform", side_effect=AssertionError("cache miss")):
            self.assertEqual(Catalog(self.root).audio.published(1,item["asset"]), expected)
        self.assertTrue(self.db.audio.published(1,item["asset"],include_status=True)["done"])
        self.db.revoke(1)
        with self.assertRaises(KeyError):
            self.db.audio.published(1,item["asset"])
        with closing(self.db.connect()) as db:
            self.assertEqual(db.execute("SELECT plays FROM videos").fetchone()[0],0)

    def test_old_and_new_only_voice_full_asr_and_isolated_preview(self):
        self.wav.write_bytes(recording_wav(b"\x00\x12" * 1600))
        self.db.add(self.wav, "音乐", "", kind="music")
        samples = b"\x03\x12" * 169600
        key, owner = "b"*32, b"a"*32
        self.db.save_recording(key,samples,0)
        with closing(self.db.connect()) as db, db:
            db.execute("DROP TABLE audio_cards")  # upgrade from a previous release
        db = Catalog(self.root)
        self.assertTrue(db.audio.prepare())
        self.assertTrue(db.audio.prepare())
        self.assertFalse(db.audio.prepare())
        with self.assertRaises(KeyError):
            db.audio.backup(key,owner)
        self.assertTrue(db.save_recording(key,samples,0,owner=owner))
        self.assertEqual(db.audio.backup(key,owner)["text"], "")
        with patch("voice.recognize",side_effect=["第一段","第二段","第三段"]) as asr:
            self.assertTrue(db.audio.transcribe())
            self.assertFalse(db.audio.transcribe())
            self.assertEqual(b"".join(call.args[0] for call in asr.call_args_list),samples)
            self.assertTrue(all(len(call.args[0])<=160000 for call in asr.call_args_list))
            self.assertTrue(all(not call.kwargs["session"].trust_env for call in asr.call_args_list))
        self.assertEqual(db.audio.backup(key,owner)["text"], "第一段第二段第三段")
        db.update(2,"家长标题","",True)
        self.assertNotIn("第一段",str([db.list(),db.sync_snapshot(),db.search("",kind="voice")]))
        self.assertEqual(db.audio.cards(db.manage())[0]["audio"]["text"], "第一段第二段第三段")
        db.add(self.wav,"语音","",kind="voice")
        with patch("voice.recognize",return_value="\n😀"*80):
            self.assertTrue(db.audio.prepare())
            self.assertTrue(db.audio.transcribe())
        info = db.audio.cards(db.manage())[0]["audio"]
        self.assertEqual(info["text"],"😀"*64)
        self.assertLess(len(json.dumps(info,ensure_ascii=False).encode()),500)

    def test_unavailable_provider_has_bounded_persistent_backoff(self):
        self.db.save_recording("e"*32, b"\x01\x23"*3200, 0, owner=b"d"*32)
        self.db.audio.prepare()
        with patch("voice.recognize", side_effect=OSError("private")) as mock, patch("builtins.print") as log:
            for index in range(4):
                with patch("audio_info.time",return_value=1000000+index*86400):
                    self.assertEqual(Catalog(self.root).audio.transcribe(),index<3)
                    self.assertFalse(self.db.audio.transcribe())
            self.assertEqual(mock.call_count,3)
            self.assertNotIn("private",str(log.call_args_list))
        status = self.db.audio.backup("e"*32,b"d"*32,include_status=True)
        self.assertEqual(status["text"],"")
        self.assertFalse(status["done"])

    def test_worker_requires_opt_in_and_tracks_pending_transcripts(self):
        self.db.save_recording("c"*32,b"\0\x23"*1200,0,owner=b"x"*32)
        self.db.audio.prepare()
        with patch("audio_info.Thread") as thread:
            self.db.audio.start()
            self.assertEqual(thread.call_count,1)
            self.assertFalse(self.db.audio.cards(self.db.manage())[0].get("audioPending"))
            self.db.audio.start(speech=True)
            self.assertEqual(thread.call_count,3)
            self.assertTrue(self.db.audio.cards(self.db.manage())[0]["audioPending"])
        with patch("voice.recognize",return_value=""):
            self.db.audio.transcribe()
        self.assertFalse(self.db.audio.cards(self.db.manage())[0].get("audioPending"))

    def test_asr_http_failure_is_not_a_silent_message(self):
        from audio_info import check_asr
        response = Mock(status_code=200, headers={"X-Api-Status-Code":"50000000"})
        with self.assertRaises(ValueError):
            check_asr(response)
        response.close.assert_called_once()
        check_asr(Mock(status_code=200, headers={"X-Api-Status-Code":"20000000"}))
        with self.assertRaises(ValueError):
            check_asr(Mock(status_code=503, headers={"X-Api-Status-Code":"20000003"}))

    @patch.dict("os.environ", BABYBOX_ASR="doubao")
    def test_no_speech_is_complete_and_preserves_other_segments(self):
        self.db.audio.speech = True
        for i, expected in enumerate(("前半段", "")):
            key = str(i)*32
            self.db.save_recording(key,bytes(3200+i*2),0,owner=b"d"*32)
            self.db.audio.prepare()
            statuses = iter((["20000000"] if expected else []) + ["20000003"])
            def request(*args, session, **kwargs):
                response = Mock(status_code=200,headers={"X-Api-Status-Code":next(statuses)})
                response.iter_content.return_value = [json.dumps({"result":{"text":"前半段"}}).encode()]
                for hook in session.hooks["response"]:
                    hook(response)
                return response
            with patch("voice.request",side_effect=request), patch("audio_info.sleep"), \
                 patch("audio_info.segments",return_value=[bytes(3200)]*(2-i)):
                self.assertTrue(self.db.audio.transcribe())
            preview = self.db.audio.backup(key,b"d"*32,include_status=True)
            self.assertEqual(preview["text"],expected)
            self.assertTrue(preview["done"])
            self.assertFalse(self.db.audio.cards(self.db.manage())[0]["audioPending"])

    def test_preview_limits_provider_calls_and_stops_consuming_audio(self):
        from audio_info import transcript
        for part, count in (("",5), ("好"*32,2), ("早"*80,1)):
            chunks = iter([bytes(3200)]*10)
            with patch("voice.recognize",return_value=part) as asr, patch("audio_info.sleep"), \
                 patch("audio_info.segments",return_value=chunks):
                self.assertEqual(transcript(self.wav,16000),(part*count)[:64])
            self.assertEqual(asr.call_count,count)
            self.assertEqual(len(list(chunks)),10-count)

    def test_duplicate_recordings_share_work_but_not_authorization(self):
        pcm = b"\x00\x24"*4800
        key, owner = "a"*32, b"a"*32
        other, other_owner = "b"*32, b"b"*32
        self.db.save_recording(key,pcm,0,owner=owner)
        self.db.save_recording(other,pcm,0,owner=other_owner)
        self.db.audio.prepare()
        self.db.audio.prepare()
        def recognize(*args, **kwargs):
            # A second worker entered while the first request is outstanding.
            with patch("voice.recognize",return_value="重复"):
                self.assertFalse(Catalog(self.root).audio.transcribe())
            return "留言"
        with patch("voice.recognize",side_effect=recognize) as asr:
            self.assertTrue(self.db.audio.transcribe())
            self.assertFalse(self.db.audio.transcribe())
            self.db.update(1,"改名","",True)
            item, = self.db.sync_snapshot()
            db = Catalog(self.root)
            self.assertEqual(db.audio.published(1,item["asset"])["text"],"留言")
            self.assertTrue(db.audio.published(1,item["asset"],include_status=True)["done"])
            db.revoke(1)
            with self.assertRaises(KeyError):
                db.audio.published(1,item["asset"],include_status=True)
            with self.assertRaises(KeyError):
                db.audio.backup(key,other_owner,include_status=True)
            self.assertNotIn("done",db.audio.backup(other,other_owner))
            self.assertEqual(db.audio.backup(other,other_owner)["text"],"留言")
            db.save_recording("c"*32,pcm,0,owner=owner)
            self.assertTrue(db.audio.backup("c"*32,owner,include_status=True)["done"])
            self.assertFalse(db.audio.transcribe())
            asr.assert_called_once()

    def test_upgrade_reuses_legacy_text_and_silence_by_exact_range(self):
        self.wav.write_bytes(recording_wav(b"\x00\x23"*16000))
        ranges = ((.1,.5),(.1001,.5001))
        for i,(start,end) in enumerate(ranges):
            self.db.add(self.wav,"语音","",kind="voice",start=start,end=end)
            self.db.audio.prepare()
            with closing(self.db.connect()) as db, db:
                db.execute("UPDATE audio_cards SET transcript=? WHERE transcript IS NULL",
                           (("原文","")[i],))
        db = Catalog(self.root)
        for i,(start,end) in enumerate((*ranges,(.1,.5001))):
            entry = db.add(self.wav,"另一个","",kind="voice",start=start,end=end)
            asset = db.sync_snapshot()[0]["asset"]
            preview = db.audio.published(entry["id"],asset,include_status=True)
            self.assertEqual(preview["done"],i<2)
            self.assertEqual(preview["text"],("原文","","")[i])
        with patch("voice.recognize",return_value="新范围") as asr:
            self.assertTrue(db.audio.transcribe())
            self.assertFalse(db.audio.transcribe())
            asr.assert_called_once()

    def test_rollback_can_read_all_assets_including_duplicates_without_waveforms(self):
        for i, expected in enumerate(("旧版可见","")):
            pcm = bytes(3200+i*2)
            self.db.save_recording(str(i)*32,pcm,0,owner=b"a"*32)
            self.db.audio.backup(str(i)*32,b"a"*32)
            self.db.save_recording(str(i+2)*32,pcm,0,owner=b"b"*32)
            with patch("voice.recognize",return_value=expected):
                self.assertTrue(self.db.audio.transcribe())
            self.db.save_recording(str(i+4)*32,pcm,0,owner=b"c"*32)
            with closing(self.db.connect()) as db:
                rows = db.execute("SELECT transcript FROM audio_cards WHERE transcript=?",(expected,))
                self.assertEqual(len(rows.fetchall()),3)

    def test_reupgrade_reuses_preview_completed_during_rollback(self):
        pcm = b"\x01\x02"*2400
        self.db.save_recording("a"*32,pcm,0,owner=b"a"*32)
        self.db.audio.prepare()
        with patch("voice.recognize",side_effect=OSError()):
            self.assertTrue(self.db.audio.transcribe())
        with closing(self.db.connect()) as db, db:
            db.execute("UPDATE audio_cards SET transcript='旧版完成'")
        db = Catalog(self.root)
        db.save_recording("b"*32,pcm,0,owner=b"b"*32)
        self.assertEqual(db.audio.backup("b"*32,b"b"*32)["text"],"旧版完成")

    def test_legacy_failures_preserve_lease_and_retry_budget_on_reupgrade(self):
        pcm = b"\x01\x02"*2400
        self.db.save_recording("a"*32,pcm,0,owner=b"a"*32)
        self.db.audio.prepare()
        with patch("audio_info.time",return_value=1000000) as now, \
             patch("voice.recognize",side_effect=OSError()) as asr:
            self.assertTrue(self.db.audio.transcribe())
            self.db.save_recording("b"*32,pcm,0,owner=b"b"*32)
            self.db.audio.backup("b"*32,b"b"*32)
            with closing(self.db.connect()) as db, db:
                rows = db.execute("SELECT attempts,after FROM audio_cards")
                self.assertEqual([tuple(row) for row in rows],[(1,1000090)]*2)
                # An older worker retried one asset after the lease expired.
                db.execute("UPDATE audio_cards SET attempts=2,after=1000800 WHERE owner=?",(b"b"*32,))
            now.return_value += 300
            catalog = Catalog(self.root)
            self.assertFalse(catalog.audio.transcribe())
            now.return_value += 600
            self.assertTrue(catalog.audio.transcribe())
            self.assertEqual(asr.call_count,2)
            with closing(catalog.connect()) as db:
                self.assertEqual(db.execute("SELECT min(attempts) FROM audio_cards").fetchone()[0],3)
            now.return_value += 86400
            self.assertFalse(Catalog(self.root).audio.transcribe())

    def test_upgrade_resolves_conflicting_legacy_copies_without_rewriting_matches(self):
        for i, text in enumerate(("", "有话", None)):
            self.db.save_recording(str(i)*32,bytes(4800),0,owner=b"o"*32)
            self.db.audio.prepare()
            with closing(self.db.connect()) as db, db:
                db.execute("""UPDATE audio_cards SET transcript=?,attempts=?,after=?
                           WHERE asset=(SELECT asset FROM videos WHERE id=?)""",
                           (text,(2,1,0)[i],(120,80,0)[i],i+1))
        catalog = Catalog(self.root)
        self.assertEqual([catalog.audio.backup(str(i)*32,b"o"*32)["text"] for i in range(3)],["有话"]*3)
        with closing(catalog.connect()) as db, db:
            self.assertEqual(db.execute("SELECT count(*) FROM audio_cards WHERE transcript='有话'").fetchone()[0],3)
            self.assertEqual(tuple(db.execute("SELECT attempts,retry_after FROM voice_previews").fetchone()),(2,120))
            self.assertEqual(db.execute("SELECT min(attempts) FROM audio_cards").fetchone()[0],2)
            self.assertEqual([r[0] for r in db.execute("SELECT after FROM audio_cards ORDER BY after")],[0,80,120])
            db.execute("""CREATE TRIGGER no_repeat BEFORE UPDATE ON audio_cards
                          BEGIN SELECT RAISE(ABORT,'unexpected rewrite'); END""")
        self.assertFalse(Catalog(self.root).audio.transcribe())

    def test_last_attempt_cannot_persist_a_final_segment_without_its_result(self):
        self.db.save_recording("a"*32,bytes(4800),0,owner=b"a"*32)
        self.db.audio.prepare()
        with closing(self.db.connect()) as db, db:
            db.execute("UPDATE audio_cards SET attempts=2")
            db.execute("""CREATE TRIGGER no_split_terminal BEFORE UPDATE ON voice_previews
                          WHEN NEW.completed>0 AND NEW.transcript IS NULL
                          BEGIN SELECT RAISE(ABORT,'interrupted before final commit'); END""")
        with patch("voice.recognize",return_value="一句话") as asr:
            self.assertTrue(Catalog(self.root).audio.transcribe())
            status = Catalog(self.root).audio.backup("a"*32,b"a"*32,include_status=True)
            self.assertEqual((status["text"],status["done"]),("一句话",True))
            asr.assert_called_once()
            with closing(self.db.connect()) as db:
                saved = db.execute("SELECT completed,prefix,transcript FROM voice_previews").fetchone()
                self.assertEqual(tuple(saved),(1,"","一句话"))

    def test_old_waveform_worker_cannot_wipe_a_shared_lease(self):
        pcm = bytes(3200)
        self.db.save_recording("a"*32,pcm,0,owner=b"a"*32)
        self.db.audio.prepare()
        with patch("voice.recognize",side_effect=OSError()), patch("audio_info.time",return_value=1000000):
            self.db.audio.transcribe()
        self.db.save_recording("b"*32,pcm,0,owner=b"b"*32)
        with closing(self.db.connect()) as db, db:
            db.execute("UPDATE audio_cards SET peaks=?,after=0 WHERE peaks IS NULL",("00"*48,))
            self.assertEqual(db.execute("SELECT min(after) FROM audio_cards").fetchone()[0],1000090)

    def test_late_worker_cannot_overwrite_completed_silence(self):
        pcm = b"\x01\x02"*2400
        self.db.save_recording("d"*32,pcm,0,owner=b"o"*32)
        self.db.audio.prepare()
        with patch("audio_info.time",return_value=1000000) as now:
            def delayed(*args, **kwargs):
                now.return_value += 600
                with patch("voice.recognize",return_value=""):
                    self.assertTrue(Catalog(self.root).audio.transcribe())
                return "迟到"
            with patch("voice.recognize",side_effect=delayed):
                self.assertTrue(self.db.audio.transcribe())
            db = Catalog(self.root)
            db.save_recording("e"*32,pcm,0,owner=b"p"*32)
            result = db.audio.backup("e"*32,b"p"*32,include_status=True)
            self.assertTrue(result["done"])
            self.assertEqual(result["text"],"")
            with patch("voice.recognize",side_effect=AssertionError("repeated silent message")):
                self.assertFalse(db.audio.transcribe())

    def test_retry_after_restart_skips_completed_segments_including_silence(self):
        key, owner = "a"*32, b"a"*32
        pcm = b"\x00\x10" * (16000*11)
        self.db.save_recording(key,pcm,0,owner=owner)
        self.db.audio.prepare()
        with patch("voice.recognize",side_effect=["开头","",OSError(),"结尾"]) as asr, \
             patch("audio_info.sleep"), patch("audio_info.time",return_value=1000000) as now:
            self.assertTrue(self.db.audio.transcribe())
            db = Catalog(self.root)
            db.save_recording("b"*32,pcm,0,owner=owner)
            status = db.audio.backup("b"*32,owner,include_status=True)
            self.assertFalse(status["done"])
            self.assertEqual(status["text"],"")
            with closing(db.connect()) as conn:
                self.assertEqual(conn.execute("SELECT min(attempts) FROM audio_cards").fetchone()[0],3)
                self.assertEqual(conn.execute("SELECT attempts FROM voice_previews").fetchone()[0],1)
            self.assertFalse(db.audio.transcribe())
            now.return_value += 86400
            db = Catalog(self.root)
            self.assertTrue(db.audio.transcribe())
            self.assertFalse(db.audio.transcribe())
            self.assertEqual(asr.call_count,4)
            result = db.audio.backup(key,owner,include_status=True)
            self.assertTrue(result["done"])
            self.assertEqual(result["text"],"开头结尾")

    def test_reject_damaged_package_and_symlink(self):
        self.db.save_recording("c"*32,b"\0\x23"*1200,0,owner=b"x"*32)
        packet, = self.root.glob("*.bin")
        packet.write_bytes(b"junk")
        with self.assertRaises((KeyError,ValueError)):
            self.db.audio.backup("c"*32,b"x"*32)
        packet.unlink()
        packet.symlink_to(self.root / 'catalog.sqlite3')
        with self.assertRaises(KeyError):
            self.db.audio.backup("c"*32,b"x"*32)
