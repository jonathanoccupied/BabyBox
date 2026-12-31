"""One-way, idempotent import from a private, read-only soundboard snapshot."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
from urllib.parse import urlsplit, unquote

from catalog import Catalog
from encoding import inspect_source
from studio_config import legacy_hosts


def local(root,url):
    if not isinstance(url,str) or not url or any(ord(ch)<32 for ch in url):
        return None
    hosts=legacy_hosts()
    try:
        parts=urlsplit(url)
        if (parts.scheme not in ('http','https') or parts.hostname not in hosts or
                parts.netloc.lower()!=f'{parts.hostname}:8787' or not parts.path.startswith('/media/')):
            return None
        relative=Path(unquote(parts.path[len('/media/'):],errors='strict'))
        if relative.is_absolute() or '..' in relative.parts:
            return None
        media=root/'media'
        if media.is_symlink():
            return None
        media=media.resolve()
        path=(media/relative).resolve()
        return path if path.is_relative_to(media) and path.is_file() else None
    except (OSError,RuntimeError,ValueError):
        return None


def restore(root,item,folder):
    picture=local(root,item.get("videoUrl"))
    audio=local(root,item.get("audioUrl"))
    if not picture or not audio:
        raise ValueError("Missing legacy video frames or sound")
    ref=folder/"legacy.mp4"
    subprocess.run(["ffmpeg","-v","error","-nostdin","-f","mjpeg","-framerate","8",
                    "-i",str(picture),"-i",str(audio),"-map","0:v","-map","1:a",
                    "-c:v","libx264","-threads","2","-crf","12","-pix_fmt","yuv420p",
                    "-c:a","aac","-b:a","96k","-movflags","+faststart","-shortest",str(ref)],
                   check=True,timeout=180)
    return ref


def prepare(root,item,folder):
    if item["kind"]=="audio":
        audio=local(root,item.get("audioUrl"))
        if not audio:
            raise ValueError("Missing audio")
        return audio,"audio"
    path=local(root,item.get("sourceUrl"))
    if path:
        return path,"original"
    preview=local(root,item.get("previewUrl"))
    if preview and preview.suffix.lower() in (".mp4",".mov",".webm"):
        return preview,"preview"
    return restore(root,item,folder),"legacy"


def import_one(db,root,item):
    origin="soundboard:"+item["id"]
    prior=db.migrated(origin)
    if prior:
        if prior["enabled"] and (item.get("published") is not True or item.get("deletedAt")):
            db.revoke(prior["id"])
            return db.migrated(origin)
        return prior
    with tempfile.TemporaryDirectory(dir=db.root) as folder:
        src,mode=prepare(root,item,Path(folder))
        kind="video" if item["kind"]=="video" else ("music" if item.get("category")=="music" else "voice")
        duration=inspect_source(src,kind)[2]
        # Exported WAVs and previews can already have their leading part removed.
        full=mode=="original" or (mode=="audio" and duration>item["duration"]+.05)
        start=item.get("trimStart",0) if full else 0
        end=min(duration,item.get("trimEnd") or duration) if full else min(duration,item["duration"])
        desc={"train":"火车 高铁 列车","message":"家人 录音","life":"生活 声音"}.get(item.get('category'),'')
        title=item["title"]
        tags=desc+" "+title.replace("_"," ")
        enabled=item.get("published") is True and not item.get("deletedAt")
        return db.add(src,title,tags,kind=kind,start=start,end=end,enabled=enabled,origin=origin,
                      provenance={"mode":mode,"record":item})


def migrate(db,root):
    items=json.loads((root/"kv/assets.json").read_text())
    results=[]
    for item in reversed(items):
        if item["kind"] not in ("video","audio"):
            continue
        entry=import_one(db,root,item)
        results.append(entry)
        print(entry['origin'],entry['id'],entry['kind'],entry['seconds'],entry['enabled'],flush=True)
    if len(set(x["id"] for x in results))!=len(results):
        raise ValueError("Duplicate source identity")
    return results


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("source",type=Path)
    parser.add_argument("target",type=Path)
    args=parser.parse_args()
    imported=migrate(Catalog(args.target),args.source)
    print(len(imported),"entries verified")
