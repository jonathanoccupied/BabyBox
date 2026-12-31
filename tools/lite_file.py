"""Build one self-contained offline file from the public Studio Lite static build."""
import base64
import hashlib
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SITE = ROOT / ".cloudflare/output/v1/workers/default/assets"
OUT = ROOT / "build-release/BabyBox-Lite.html"


def asset(site, src):
    if not re.fullmatch(r"/assets/((cub|reading-book|television)-[\w-]+\.png|index-[\w-]+\.(js|css))", src):
        raise ValueError(f"Unexpected asset {src}")
    path = site / src[1:]
    if path.is_symlink() or path.resolve().parent != site.resolve() / "assets":
        raise ValueError("Asset outside the static site")
    return path.read_bytes()


def encode(data):
    return base64.b64encode(data).decode("ascii")


def page(site):
    html = (site / "index.html").read_text(encoding="utf-8")
    directives = ["default-src 'none'", "img-src data: blob:", "media-src blob:",
                  "connect-src 'none'", "base-uri 'none'", "form-action 'none'"]
    for tag, pattern, opening in [
        ("script", r'<script type="module" crossorigin src="([^"]+)"></script>', '<script type="module">'),
        ("style", r'<link rel="stylesheet" crossorigin href="([^"]+)">', "<style>"),
    ]:
        matches = list(re.finditer(pattern, html))
        if len(matches) != 1:
            raise ValueError(f"Expected a single {tag} bundle")
        match = matches[0]
        content = asset(site, match[1]).decode("utf-8").replace("\r\n", "\n")
        if f"</{tag}" in content.lower():
            raise ValueError(f"Unescaped closing {tag}")
        digest = encode(hashlib.sha256(content.encode("utf-8")).digest())
        directives.append(f"{tag}-src 'sha256-{digest}'")
        html = html.replace(match[0], f"{opening}{content}</{tag}>")
    html = re.sub(r'((?:src|href)=")(/assets/[^"]+\.png)"',
                  lambda m: m[1] + "data:image/png;base64," + encode(asset(site, m[2])) + '"', html)
    if "/assets/" in html or html.count("<head>") != 1:
        raise ValueError("Unexpected static build. Check for remaining external resources.")
    policy = "; ".join(directives)
    return html.replace("<head>", f'<head>\n  <meta http-equiv="Content-Security-Policy" content="{policy}">')


if __name__ == "__main__":
    if not (SITE / "index.html").is_file():
        raise SystemExit("Run npm ci && npm run build first.")
    OUT.parent.mkdir(exist_ok=True)
    OUT.write_text(page(SITE), encoding="utf-8")
    print(OUT)
