"""Plan private Doubao prompts offline. Cloud synthesis is opt-in and billable."""
import argparse
import hashlib
from math import sin, pi
import struct
import subprocess
from voice import PROJECT, SPEAKER, synthesize

LINES = {
    "start":"你好呀，我是小特。叫叫我，或者点点小熊吧。",
    "bear":"我在呀，想跟我说什么呀？",
    "music":"一起听歌吧。",
    "video":"好呀，来看看吧。",
    "listen":"我们来听听小小的声音吧。",
    "record":"听到嘀的一声就可以说啦。",
    "replay":"录好啦，听听看。",
    "empty":"我没听清呢，点一下麦克风，再试试吧。",
    "storage":"没能存下来。请大人来帮忙吧。",
    "missing":"哎呀，没放出来。换一个试试吧。",
    "nomatch":"我没找到，换一个好不好？",
    "clarify":"有好几个呢，再跟我说说，是哪一个呀？",
    "star":"夜空里，有颗小星星。它眨眨眼睛，轻轻地说，晚安。"
}


def render(name, text, path, folder):
    cached = path.is_file()
    pcm = path.read_bytes() if cached else synthesize(text)
    if len(pcm) % 2 or not 3200 < len(pcm) < 370000:
        raise ValueError(f'Invalid audio for {name}')
    if not cached:
        path.write_bytes(pcm)
    if name == 'record':
        pcm += bytes(3200) + b''.join(
            struct.pack('<h', int(6200*sin(2*pi*790*i/16000)*sin(pi*i/3200))) for i in range(3200))
    output = folder / 'media' / ('voices' if name == 'star' else 'prompts') / (name+'.mp3')
    output.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['ffmpeg', '-v', 'error', '-nostdin', '-y', '-f', 's16le', '-ar', '16000',
                    '-ac', '1', '-i', 'pipe:0', '-b:a', '64k', '-ar', '16000', str(output)],
                   input=pcm, check=True, timeout=15)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--synthesize', action='store_true', help='Enable paid requests for missing prompts')
    parser.add_argument('--max-new', type=int, help='Maximum number of new cloud requests')
    args = parser.parse_args(argv)
    folder = PROJECT / 'build-local' / 'doubao-prompts'
    cache = folder / 'cache'
    files = {name: cache / (hashlib.sha256((SPEAKER + '\0' + text).encode()).hexdigest()+'.pcm')
             for name, text in LINES.items()}
    missing = sum(not path.is_file() for path in files.values())
    print(f'Planned {len(LINES)} private prompts, {missing} uncached.')
    if not args.synthesize and args.max_new is None:
        return
    if not SPEAKER:
        parser.error('Configure an authorized Doubao speaker first')
    if not args.synthesize or args.max_new is None or args.max_new < missing:
        parser.error('Paid speech requires --synthesize and --max-new covering all missing prompts')
    cache.mkdir(mode=0o700, parents=True, exist_ok=True)
    for name, text in LINES.items():
        render(name, text, files[name], folder)
    print('Private prompts staged in build-local/doubao-prompts/media')


if __name__ == '__main__':
    main()
