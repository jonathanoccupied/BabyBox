from pathlib import Path
from playwright.sync_api import sync_playwright
from PIL import Image
import argparse
import os
from time import monotonic

parser = argparse.ArgumentParser(description='Click the native GSP simulator and verify its visible states')
parser.add_argument('--chat', action='store_true', help='Capture scripted BABYBOX_SIM_CHAT=1 turns')
parser.add_argument('--url', default='http://127.0.0.1:3222/')
parser.add_argument('--out', type=Path, default=Path('build-tests/screens'))
args = parser.parse_args()
args.out.mkdir(parents=True, exist_ok=True)


def check(page):
    page.set_default_timeout(5000)
    page.goto(args.url)
    page.wait_for_timeout(850)
    canvas=page.locator('canvas#screen')
    def shot(name):
        canvas.screenshot(path=args.out / (name+'.png'),timeout=3500)
    def tap(x,y,name,ms=825):
        canvas.click(position={'x':x,'y':y},delay=88)
        page.wait_for_timeout(ms)
        shot(name)
    def swipe(start,end,name):
        box=canvas.bounding_box()
        x=box['x']+240
        page.mouse.move(x,box['y']+start)
        page.mouse.down()
        for step in range(1,9):
            page.mouse.move(x,box['y']+start+(end-start)*step/8)
            page.wait_for_timeout(22)
        shot(name+'-drag')
        page.mouse.up()
        page.wait_for_timeout(670)
        shot(name)
    def sideways(start,end,name):
        box=canvas.bounding_box()
        y=box['y']+179
        page.mouse.move(box['x']+start,y)
        page.mouse.down()
        for step in range(1,9):
            page.mouse.move(box['x']+start+(end-start)*step/8,y)
            page.wait_for_timeout(22)
        shot(name+'-drag')
        page.mouse.up()
        page.wait_for_timeout(380)
        shot(name)
    def pixel(name,x,y):
        with Image.open(args.out / (name+'.png')) as img:
            return img.convert('RGB').getpixel((x,y))
    def frame(name):
        with Image.open(args.out / (name+'.png')) as img:
            assert img.size == (480,480)
            return img.convert('RGB').tobytes()
    shot('home')
    if args.chat:
        canvas.click(position={'x':240,'y':240},delay=85)
        start=monotonic()
        # Two mock answers, then five seconds of silence. Anchor captures to
        # the wake tap so screenshot latency does not accumulate across turns.
        # Greeting 1300 ms, then twice (1400 listen + 1300 think + 1900 reply).
        # Midpoint samples guard against a one-frame change of background.
        captures=[(545,'greeting'),(1470,'raise'),(2120,'listening'),(2900,'lower'),
                  (3340,'thinking'),(3800,'anticipate'),(4320,'reply1'),(4975,'reply1-soft'),(5410,'reply1-open'),
                  (6770,'listening2'),(7940,'thinking2'),(9540,'reply2'),
                  (11400,'quiet'),(12800,'quiet2'),(16500,'returned')]
        for at,name in captures:
            page.wait_for_timeout(max(0,at-(monotonic()-start)*1000))
            shot(name)
        for names,expected in [
            (('greeting','reply1','reply2'),(255,170,109)),
            (('listening','listening2','quiet'),(98,218,206)),
            (('thinking','thinking2'),(159,162,233)),
        ]:
            for name in names:
                actual=pixel(name,250,20)
                assert max(abs(a-b) for a,b in zip(actual,expected))<20,(name,actual)
        # Changing subtitles alone must not count as mouth movement.
        assert len({frame(n)[:480*375*3] for n in ('reply1','reply1-soft','reply1-open')})>=2
        def subtitles(name,speaker=None):
            with Image.open(args.out / (name+'.png')) as img:
                colors=img.convert('RGB').crop((30,376,450,454)).getcolors(420*78)
            def near(rgb):
                return sum(n for n,color in colors if max(abs(a-b) for a,b in zip(rgb,color))<8)
            size=near((16,24,41))
            if speaker is None:
                assert size<500,(name,size)
            else:
                assert size>3500 and near((255,255,255))>100 and near(speaker)>30,(name,size)
            return size
        child,bear=(132,230,214),(255,186,132)
        subtitles('greeting',bear)
        assert subtitles('listening',child)<subtitles('thinking',child)
        assert subtitles('reply1',bear)<subtitles('reply1-soft',bear)
        subtitles('reply2',bear)
        subtitles('quiet2')
        # Both transitions must show a moving arm and retain a visible face.
        for name in ('raise','lower','anticipate'):
            r,g,b=pixel(name,245,200)
            assert r>g>b,(name,r,g,b)
        assert frame('raise') not in (frame('greeting'),frame('listening'))
        assert frame('lower') not in (frame('listening'),frame('thinking'))
        assert frame('anticipate') not in (frame('thinking'),frame('reply1'))
        assert len({frame(n) for n in ('listening','thinking','reply1')})==3
        assert frame('home')==frame('returned')
        print('Two spoken replies, live captions, listening, thinking and quiet timeout PASS')
        return
    tap(242,239,'ask')
    tap(354,381,'ask-again',360)
    tap(56,56,'return-home',450)
    assert frame('home')==frame('return-home')
    tap(106,95,'gallery',440)
    assert len({pixel('gallery',x,y) for x in (180,400) for y in (180,370)})==4
    assert pixel('gallery',62,50)==pixel('gallery',180,180)
    sideways(10,47,'edge-cancel')
    assert frame('gallery')==frame('edge-cancel')!=frame('edge-cancel-drag')
    sideways(10,280,'edge-home')
    assert frame('edge-home')==frame('home')
    tap(106,95,'gallery-reopen',380)
    swipe(350,110,'gallery-more')
    assert len({frame(n) for n in ('gallery','gallery-more-drag','gallery-more')})==3
    swipe(110,350,'gallery-return')
    assert frame('gallery-return')==frame('gallery')
    tap(128,174,'movie',850)
    page.wait_for_timeout(485)
    shot('movie-moving')
    swipe(350,110,'second')
    swipe(350,110,'third')
    swipe(110,350,'second-back')
    colors=[pixel(n,235,430) for n in ('second','third','second-back')]
    assert colors[0]==colors[2] and colors[0]!=colors[1], colors
    assert colors[0][0]>colors[0][1] and colors[1][1]>colors[1][0], colors
    swipe(255,218,'cancel')
    assert pixel('cancel',235,430)==colors[0]
    tap(388,385,'controls',350)
    assert pixel('controls',240,240)!=colors[0]
    page.wait_for_timeout(1500)
    shot('hidden')
    assert pixel('hidden',240,240)==colors[0]
    tap(240,240,'paused',420)
    tap(392,377,'edge',320)
    tap(240,240,'resume',380)
    tap(233,219,'pause2',420)
    tap(60,61,'videos-back',400)
    assert frame('videos-back')==frame('gallery')
    sideways(12,253,'home2')
    tap(352,116,'songs',440)
    def rows(name,count=4):
        background=pixel(name,240,0)
        for i in range(count):
            y=69+116*i
            assert pixel(name,230,y)!=background, (name,i)
            assert pixel(name,230,y+55)==background, (name,i)
            assert pixel(name,24,y)==pixel(name,455,y), (name,i)
    rows('songs')
    swipe(350,110,'more-songs')
    assert frame('more-songs')!=frame('songs')
    tap(228,161,'music')
    rows('music',3)
    tap(420,161,'music-paused',360)
    page.wait_for_timeout(530)
    shot('music-held')
    assert frame('music')!=frame('music-paused')==frame('music-held')
    tap(329,205,'music-resumed',380)
    assert pixel('music-resumed',61,183)==pixel('music',61,183)!=pixel('music-paused',61,183)
    sideways(12,243,'home3')
    tap(352,116,'background-song',450)
    rows_in_motion=frame('background-song')
    assert rows_in_motion!=frame('songs') and rows_in_motion!=frame('more-songs')
    assert pixel('background-song',61,183)==pixel('music',61,183)
    sideways(350,90,'song-photos')
    tap(128,174,'background-photo',550)
    swipe(350,110,'background-photo-next')
    assert frame('background-photo-next')!=frame('background-photo')
    tap(240,240,'background-controls',300)
    tap(60,60,'background-back',400)
    assert frame('background-back')==frame('song-photos')
    sideways(10,230,'background-home')
    # Interrupt a second-page song. Both the selected row and exact played
    # segment must return, without restarting until the user taps the card.
    tap(352,116,'before-interrupt',420)
    tap(360,182,'song-stopped-at',400)
    sideways(12,230,'before-rec')
    tap(350,365,'interrupt-rec',500)
    tap(60,60,'after-rec',450)
    tap(352,116,'song-remembered',460)
    assert frame('song-stopped-at')==frame('song-remembered')
    page.wait_for_timeout(900)
    shot('resume-waiting')
    assert frame('resume-waiting')==frame('song-remembered')
    tap(324,185,'song-continued',480)
    assert pixel('song-continued',61,183)==pixel('music',61,183)
    def progress(name):
        with Image.open(args.out / (name+'.png')) as img:
            # Rightmost pixel in the played bar including its thumb.
            return max(x for x in range(196,444) if img.getpixel((x,205))==img.getpixel((196,205)))
    assert progress('song-continued')>=progress('song-remembered')>204
    page.wait_for_timeout(1800)
    shot('song-advanced')
    assert progress('song-advanced')>progress('song-continued')
    sideways(10,230,'music-home')
    sideways(375,95,'voice-list')
    rows('voice-list')
    page.wait_for_timeout(650)
    shot('voice-list-held')
    assert frame('voice-list-held')==frame('voice-list')
    tap(414,48,'notes',420)
    assert frame('notes')!=frame('voice-list')
    page.wait_for_timeout(740)
    shot('voice-progress')
    assert frame('voice-progress')!=frame('notes')
    tap(278,89,'wave-paused',390)
    page.wait_for_timeout(510)
    shot('wave-held')
    assert frame('wave-held')==frame('wave-paused')!=frame('voice-progress')
    tap(181,46,'voice-resumed',420)
    assert pixel('voice-resumed',61,70)==pixel('notes',61,70)!=pixel('wave-paused',61,70)
    sideways(10,230,'home4')
    tap(350,364,'record-ready',550)
    tap(239,401,'record-held',850)  # The stop button is absent until capture.
    assert frame('record-held')==frame('record-ready')
    tap(60,60,'record-back',450)
    assert frame('record-back')==frame('home')
    tap(350,364,'record-again',450)
    assert frame('record-again')==frame('record-ready')
    tap(240,221,'record',850)
    assert pixel('record',174,413)!=pixel('record-ready',174,413)
    tap(240,221,'saving',130)
    page.wait_for_timeout(1300)
    shot('replayed')
    tap(60,60,'home5',440)
    home = frame('home')
    for n in range(2,6):
        assert frame('home'+str(n)) == home, n
    assert len({frame(n) for n in ('home','ask','movie','music','notes','record')}) == 6
    assert frame('replayed')!=frame('record')
    tap(440,240,'saved-voices',420)
    assert frame('saved-voices')!=frame('voice-list')
    tap(124,68,'saved-message',420)
    assert frame('saved-message')!=frame('saved-voices')
    sideways(10,230,'saved-home')
    assert frame('saved-home')==home
    assert frame('movie') != frame('movie-moving')
    assert frame('paused') == frame('edge') != frame('resume')
    tap(113,90,'gallery-again',440)
    assert frame('gallery-again')==frame('gallery')
    tap(128,174,'direct',850)
    tap(240,240,'held',580)
    page.wait_for_timeout(480)
    shot('still')
    assert frame('held') == frame('still')
    tap(48,60,'direct-back',460)
    assert frame('direct-back')==frame('gallery')
    sideways(10,230,'home6')
    assert home == frame('home6')
    tap(113,90,'select-type',380)
    sideways(330,292,'kind-cancel')
    assert frame('select-type')==frame('kind-cancel')!=frame('kind-cancel-drag')
    sideways(355,88,'go-music')
    rows('go-music',3)
    assert pixel('go-music',61,183)==pixel('music-paused',61,183)
    assert progress('go-music')>=progress('song-advanced')
    sideways(355,88,'photos')
    assert frame('photos')!=frame('gallery')
    tap(128,174,'photo',720)
    page.wait_for_timeout(750)
    shot('photo-held')
    assert frame('photo')==frame('photo-held')
    swipe(350,110,'photo-next')
    assert frame('photo')!=frame('photo-next')
    tap(240,240,'photo-controls',350)
    assert pixel('photo-controls',240,240)==pixel('photo-next',240,240)
    tap(60,60,'photo-back',450)
    assert frame('photo-back')==frame('photos')
    sideways(10,230,'home7')
    assert frame('home7')==home
    tap(113,90,'select-voice',380)
    sideways(120,389,'cloud-voices')
    assert len({frame(n) for n in ('select-voice','cloud-voices-drag','cloud-voices')})==3
    assert len({frame(n) for n in ('gallery','photos','cloud-voices','songs')})==4
    assert frame('cloud-voices')==frame('saved-voices')
    tap(355,174,'cloud-voice',400)
    tap(65,182,'voice-paused',350)
    assert frame('cloud-voice')!=frame('voice-paused')
    sideways(10,230,'home8')
    assert frame('home8')==home
    print('Native GSP galleries, swipes, still photos, audio, playback and recording PASS')


with sync_playwright() as tools:
    chrome = os.getenv('CHROME', '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome')
    browser = tools.chromium.launch(executable_path=chrome, headless=True)
    try:
        check(browser.new_page(viewport={'width':1280,'height':970}))
    finally:
        browser.close()
