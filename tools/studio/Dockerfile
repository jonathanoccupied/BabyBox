FROM python:3.12.13-slim-bookworm AS base
RUN sed -i 's|http://deb.debian.org|https://deb.debian.org|g' /etc/apt/sources.list.d/debian.sources && \
    apt-get update -qq && apt-get install -y --no-install-recommends ffmpeg espeak-ng && rm -rf /var/lib/apt/lists/*
RUN python -m pip install --no-cache-dir --upgrade pip==26.3.1 && \
    python -m pip install --no-cache-dir requests==2.34.2 pyvips==3.2.0 pyvips-binary==8.18.8
RUN install -d -o 1000 -g 100 /media/xiaote
WORKDIR /app/tools/studio
ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1 OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
COPY --chmod=0644 tools/studio/*.py tools/studio/index.html tools/studio/*.css tools/studio/*.js ./
COPY components/app_hello/ui/art/ /app/components/app_hello/ui/art/
COPY --chown=1000:100 tools/studio/lesson_assets/ ./lesson_assets/
USER 1000:100
RUN python -m pip check && python -B -c "from importlib.util import find_spec; from images import audio_cover; assert find_spec('PIL') is None; audio_cover('music', '0123456789ab')"
RUN python -B -c "from lessons import ITEMS, pack; pack(list(ITEMS)[:9])"
ENTRYPOINT ["python","server.py"]

# The compatibility image is opt-in. BuildKit skips this stage for the
# normal device, so a fresh checkout needs no local embedding files.
FROM base AS legacy
USER root
RUN pip install --no-cache-dir numpy==2.2.6 onnxruntime==1.22.1
COPY --chmod=0644 build-local/embeddings/vocab.txt build-local/embeddings/bge-small-zh-v1.5.onnx /app/build-local/embeddings/
USER 1000:100
RUN python -m pip check && python -B -c "from importlib.util import find_spec; assert find_spec('PIL') is None"

FROM base AS offline
USER root
# The ARM64 Vosk wheel links libatomic.so.1. Test the native imports as the runtime user.
RUN apt-get update -qq && apt-get install -y --no-install-recommends libatomic1 && rm -rf /var/lib/apt/lists/*
RUN python -m pip install --no-cache-dir vosk==0.3.45 numpy==2.2.6 onnxruntime==1.22.1 pypinyin==0.55.0
USER 1000:100
COPY --chmod=0644 tools/studio/album-sample.wav ./
RUN python -B -c "import vosk, onnxruntime, pypinyin; from voice_lab import sample; sample()"
ENV STUDIO_MEDIA_ONLY=1

FROM base AS media
ENV STUDIO_MEDIA_ONLY=1
