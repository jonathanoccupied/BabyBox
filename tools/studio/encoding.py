"""Make native Mosaico frames from the original source. Only local media inputs."""
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import threading

RATE = 16000
FPS = 10
FAST_FPS = 20
# 480-square motion at q=5 can exceed 1.3 MiB/s. Give the S31 headroom
# for audio and jitter on the 20 fps path. The original and 10 fps stay intact.
STREAM_QUANTIZER = "11"
FAST_FLAG = 1 << 31
PCM_BYTES = RATE * 2 // FPS
JPEG_LIMIT = 196608
MAX_SECONDS = 3 * 3600
FORMATS = "mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,avi,mpegts,mpeg,mjpeg,asf,flv,wav,mp3,flac,ogg,aac,aiff"
# Crop the largest square in display space before resizing, including non-square pixel sources.
FILTER = (f"fps={FPS}:start_time=0:eof_action=pass,"
          "crop='min(iw,ih/sar)':'min(ih,iw*sar)':exact=1,"
          "scale=480:480:flags=lanczos,setsar=1")


def input_args(path):
    return ["-v", "error", "-protocol_whitelist", "file,pipe", "-format_whitelist", FORMATS,
            "-i", os.fspath(path.absolute())]


def inspect_source(path,kind):
    if kind not in ('video','music','voice'):
        raise ValueError("素材类型无效")
    result=subprocess.run(["ffprobe",*input_args(path),"-show_entries",
                           "format=format_name,duration:stream=codec_type,width,height","-of","json"],
                          capture_output=True,timeout=30,stdin=subprocess.DEVNULL)
    if result.returncode:
        raise ValueError("无法读取素材")
    info=json.loads(result.stdout)
    streams=info.get("streams",[])
    sound=any(x['codec_type']=='audio' for x in streams)
    if kind=='video' and not any(x['codec_type']=='video' for x in streams):
        raise ValueError('没有可播放的视频')
    if kind!='video' and not sound:
        raise ValueError('没有可播放的音频')
    if any(x.get('height',0)*x.get('width',0)>4096*4096 for x in streams):
        raise ValueError('素材分辨率过大')
    fmt=info['format']['format_name'].split(',')[0]
    mime={'wav':'audio/wav','mp3':'audio/mpeg','flac':'audio/flac','ogg':'audio/ogg',
          'aac':'audio/aac','aiff':'audio/aiff','matroska':'video/webm' if kind=='video' else 'audio/webm',
          'mov':'video/mp4' if kind=='video' else 'audio/mp4'}.get(fmt,'application/octet-stream')
    duration=float(info['format'].get('duration','0'))
    if not math.isfinite(duration) or not 0<duration<=86400:
        raise ValueError('请使用时长明确的媒体文件')
    return sound,mime,duration


def bounds(duration,start,end):
    if end is None:
        end=duration
    if any(type(v) not in (float,int) or not math.isfinite(v) for v in (start,end)):
        raise ValueError("剪辑区间无效")
    if not 0<=start<min(end,duration) or end>duration+.05 or end-start>MAX_SECONDS:
        raise ValueError("剪辑时间超出范围")
    return start,min(end,duration)


@contextmanager
def pipeline(path, args, start, length, *, truncate=False):
    command = ["ffmpeg","-nostdin","-xerror","-threads","2","-ss",str(start),*input_args(path),
               "-map_metadata","-1","-t",str(length),*args,"pipe:1"]
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as process:
        expiry = threading.Timer(3600, process.kill)
        expiry.start()
        try:
            yield process.stdout
            all_read = not truncate or not process.stdout.read(1)
            if all_read and process.wait(timeout=15) != 0:
                raise ValueError("转码失败，请检查媒体是否损坏")
        finally:
            expiry.cancel()
            if process.poll() is None:
                process.kill()


def jpeg_frames(stream):
    buf = bytearray()
    while True:
        chunk = stream.read(32768)
        if not chunk:
            if buf:
                raise ValueError("视频末帧不完整")
            return
        buf.extend(chunk)
        while (end := buf.find(b"\xff\xd9")) >= 0:
            frame = bytes(buf[:end + 2])
            del buf[:end + 2]
            if not frame.startswith(b"\xff\xd8") or b"\xff\xc0" not in frame or len(frame) > JPEG_LIMIT:
                raise ValueError("无法转换成设备支持的视频帧")
            yield frame
        if len(buf) > JPEG_LIMIT:
            raise ValueError("视频帧过大")


def mux(video, audio, output, thumb, *, fast=False):
    fps = FAST_FPS if fast else FPS
    pcm_bytes = RATE * 2 // fps
    frames = 0
    for jpeg in jpeg_frames(video):
        if frames >= MAX_SECONDS * fps:
            raise ValueError("单个视频最长三小时，请分段后再上传")
        if thumb and frames in (0, fps):
            thumb.write_bytes(jpeg)
        pcm = audio.read(pcm_bytes) if audio else b""
        output.write(struct.pack("<I", len(jpeg) | (FAST_FLAG if fast else 0)))
        output.write(pcm.ljust(pcm_bytes, b"\0"))
        output.write(jpeg)
        frames += 1
    if not frames:
        raise ValueError("视频太短或没有可用画面")
    return frames / fps


def audio_packets(audio, output, cover=None):
    # Use the same transport as video. Audio screens keep their own artwork.
    black = subprocess.check_output(["ffmpeg","-nostdin","-v","error","-f","lavfi","-i",
        "color=black:s=320x240","-frames:v","1","-threads","1","-pix_fmt","yuvj420p",
        "-f","mjpeg","pipe:1"],timeout=10)
    frames=0
    while pcm:=audio.read(PCM_BYTES):
        jpeg = cover if frames == 0 and cover else black
        output.write(struct.pack("<I",len(jpeg))+pcm.ljust(PCM_BYTES,b'\0')+jpeg)
        frames+=1
    if frames==0:
        raise ValueError("没有音频")
    return frames/FPS


def convert(source,target,thumb,kind,start,end,has_audio,*,fast=False,audio_cover=None):
    filters=FILTER.replace(f"fps={FPS}:",f"fps={FAST_FPS}:") if fast else FILTER
    picture=["-map","0:V:0","-vf",filters,"-c:v","mjpeg","-q:v",STREAM_QUANTIZER if fast else "5","-pix_fmt","yuvj420p",
             "-threads","1","-f","mjpeg"]
    sound=["-map","0:a:0","-ac","1","-ar",str(RATE),"-af","aresample=async=1:first_pts=0","-f","s16le"]
    with target.open("xb") as output:
        if kind!='video':
            with pipeline(source,sound,start,end-start) as pcm:
                return audio_packets(pcm,output,audio_cover)
        with pipeline(source,picture,start,end-start) as frames:
            if not has_audio:
                return mux(frames,None,output,thumb,fast=fast)
            with pipeline(source,sound,start,end-start,truncate=True) as pcm:
                return mux(frames,pcm,output,thumb,fast=fast)
