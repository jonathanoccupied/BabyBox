"""Convert stills and audio covers to the device's bounded baseline JPEG format."""
from colorsys import hls_to_rgb

import pyvips

from encoding import JPEG_LIMIT

IMAGE_LIMIT = 24 * 1024 * 1024
PIXEL_LIMIT = 25_000_000
EDGE = 480
PREVIEW_LIMIT = 28 * 1024
INVALID_IMAGE = "请上传有效的 JPEG、PNG 或 WebP 静态图片"
# Do not retain family photos in the shared operation cache between requests.
pyvips.cache_set_max(0)
pyvips.concurrency_set(2)


def encode(image, qualities=(90, 78, 64), limit=JPEG_LIMIT):
    # Noise can push even a square 480 px frame beyond the decoder's limit.
    frame = image.copy_memory()
    for level in qualities:
        jpeg = frame.jpegsave_buffer(Q=level, subsample_mode="on", interlace=False, keep=0)
        if len(jpeg) <= limit:
            return bytes(jpeg)
    raise ValueError("图片无法压缩到设备支持的大小")


def check_png(data):
    # The PNG loader exposes only the first frame. Check actual chunk boundaries
    # for animation controls, not arbitrary bytes inside compressed pixel data.
    offset = 8
    while offset + 12 <= len(data):
        length = int.from_bytes(data[offset:offset + 4], "big")
        tag = data[offset + 4:offset + 8]
        offset += 12 + length
        if tag in (b"acTL", b"fcTL", b"fdAT"):
            raise ValueError("请选择静态图片")
        if tag == b"IEND" and not length and offset == len(data):
            return
    raise ValueError(INVALID_IMAGE)


def load_still(data):
    # Never dispatch arbitrary uploads to the library's other loaders.
    if data.startswith(b"\xff\xd8\xff"):
        return pyvips.Image.jpegload_buffer(data, fail_on="warning"), "image/jpeg"
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        check_png(data)
        return pyvips.Image.pngload_buffer(data, fail_on="warning"), "image/png"
    if data.startswith(b"RIFF") and data[8:12] == b"WEBP":
        return pyvips.Image.webpload_buffer(data, fail_on="warning"), "image/webp"
    raise ValueError(INVALID_IMAGE)


def square(source, edge):
    oriented = source.autorot()
    side = min(oriented.width, oriented.height)
    frame = oriented.crop((oriented.width - side) // 2, (oriented.height - side) // 2,
                          side, side).colourspace("srgb")
    if frame.hasalpha():
        frame = frame.flatten(background=[255, 255, 255])
    return frame.resize(edge / side, kernel="lanczos3")


def still(path):
    """Return a metadata-free square JPEG and the verified original MIME type."""
    if not 0 < path.stat().st_size <= IMAGE_LIMIT:
        raise ValueError("图片不能超过 24 MB")
    try:
        source, mime = load_still(path.read_bytes())
        if source.width * source.height > PIXEL_LIMIT or (
                source.get_typeof("n-pages") and source.get("n-pages") != 1):
            raise ValueError("请选择不超过 2500 万像素的静态图片")
        return encode(square(source, EDGE)), mime
    except (OSError, pyvips.Error) as error:
        raise ValueError(INVALID_IMAGE) from error


def preview(jpeg):
    """Keep the native decoder dimensions, but fit one tile into a small transfer."""
    if not 0 < len(jpeg) <= JPEG_LIMIT:
        raise ValueError("预览图大小无效")
    try:
        source = pyvips.Image.jpegload_buffer(jpeg, fail_on="warning")
        size = (source.width, source.height)
        if size not in ((EDGE, EDGE), (320, 240)):
            raise ValueError("预览图尺寸无效")
        if size == (EDGE, EDGE) and len(jpeg) <= PREVIEW_LIMIT and not source.get("jpeg-multiscan"):
            return jpeg
        tile = square(source, 192).resize(EDGE / 192, kernel="linear")
        return encode(tile, (70, 48, 30, 15), PREVIEW_LIMIT)
    except pyvips.Error as error:
        raise ValueError("无法读取预览图") from error


def audio_cover(kind, asset):
    """Render only trusted, font-independent shapes with numeric colours and radii."""
    hue = int(asset[:4], 16) / 65536

    def tint(lightness):
        return "#%02x%02x%02x" % tuple(round(x * 255) for x in hls_to_rgb(hue, lightness, .68))

    ink = tint(.25)
    if kind == "music":
        symbol = f"""<g fill="{ink}">
          <path d="M187 171 L331 138 V270 H309 V185 L211 208 V298 H189 V213 H187 Z"/>
          <ellipse cx="173" cy="304" rx="37" ry="27"/>
          <ellipse cx="293" cy="276" rx="37" ry="27"/>
        </g>"""
    else:
        symbol = f"""<rect x="195" y="128" width="90" height="134" rx="45" fill="{ink}"/>
        <path d="M164 213 A76 80 0 0 0 316 213 M240 292 V340 M197 340 H283"
              stroke="{ink}" stroke-width="18" fill="none"/>"""
    dots = "".join(f'<circle cx="{44 if i < 4 else 436}" cy="{126 + 76 * (i % 4)}" '
                   f'r="{5 + int(digit, 16)}"/>' for i, digit in enumerate(asset[4:12]))
    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" width="{EDGE}" height="{EDGE}">
      <rect width="100%" height="100%" fill="{tint(.80)}"/>
      <circle cx="240" cy="240" r="164" fill="{tint(.95)}"/>
      {symbol}<g fill="{tint(.52)}">{dots}</g>
    </svg>"""
    return encode(pyvips.Image.svgload_buffer(svg.encode()).flatten(), (83, 72))
