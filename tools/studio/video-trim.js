// Shared local preview; the family server performs the final cut.
'use strict';
window.createWorkspace = (() => {
const MAX_CLIP_SECONDS = Infinity;
const PLAY_ICON = '<svg viewBox="0 0 24 24" fill="currentColor"><path d="m8 5 11 7-11 7V5Z"/></svg>';
const PAUSE_ICON = '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M7 5h3.5v14H7V5Zm6.5 0H17v14h-3.5V5Z"/></svg>';

function $(selector, root = document) {
  return root.querySelector(selector);
}

function clamp(value, min, max) {
  return Math.min(max, Math.max(min, value));
}

function formatTime(seconds) {
  const safe = Math.max(0, Number(seconds) || 0);
  const whole = Math.floor(safe);
  const mins = Math.floor(whole / 60);
  const secs = whole % 60;
  const frac = Math.floor((safe - whole) * 10);
  return `${mins}:${String(secs).padStart(2, '0')}.${frac}`;
}

function createWorkspace() {
  const video = $('#trim-video');
  const playToggle = $('#trim-play-toggle');
  const timeline = $('#trim-timeline');
  const track = timeline?.querySelector('.trim-track');
  const selection = $('#trim-selection');
  const handleStart = $('#trim-handle-start');
  const handleEnd = $('#trim-handle-end');
  const playhead = $('#trim-playhead');
  const meta = $('#trim-meta');
  const status = $('#trim-status');
  if (!video || !playToggle || !timeline || !track || !selection || !handleStart || !handleEnd || !playhead || !meta || !status) {
    throw new Error('剪辑工作区 DOM 未就绪');
  }

  const state = {
    file: null,
    objectUrl: null,
    duration: 0,
    start: 0,
    end: MAX_CLIP_SECONDS,
    appliedStart: 0,
    appliedEnd: 0,
    dirty: false,
    playing: false,
    drag: null,
    onChange: null
  };

  const setStatus = (text) => { status.textContent = text; };

  const setPlayUi = (playing) => {
    state.playing = playing;
    playToggle.setAttribute('aria-pressed', playing ? 'true' : 'false');
    playToggle.setAttribute('aria-label', playing ? '暂停选区' : '播放选区');
    const iconHost = playToggle.querySelector('[data-trim-play-icon]') || playToggle;
    iconHost.innerHTML = playing ? PAUSE_ICON : PLAY_ICON;
  };

  const normalize = () => {
    const maxStart = Math.max(0, state.duration - 0.2);
    state.start = clamp(state.start, 0, maxStart);
    const maxEnd = Math.min(state.duration, state.start + MAX_CLIP_SECONDS);
    const minEnd = Math.min(state.duration, state.start + 0.2);
    state.end = clamp(state.end, minEnd, maxEnd);
    if (state.end - state.start > MAX_CLIP_SECONDS) state.end = state.start + MAX_CLIP_SECONDS;
  };

  const updatePlayhead = () => {
    if (!state.duration) {
      playhead.hidden = true;
      return;
    }
    const time = clamp(video.currentTime || state.start, 0, state.duration);
    playhead.hidden = false;
    playhead.style.left = `${(time / state.duration) * 100}%`;
  };

  const sync = () => {
    normalize();
    const selected = state.end - state.start;
    meta.textContent = state.duration
      ? `总长 ${formatTime(state.duration)} · 选区 ${formatTime(state.start)} → ${formatTime(state.end)}（${selected.toFixed(1)} 秒）`
      : '尚未载入原片';
    if (state.duration) {
      const left = (state.start / state.duration) * 100;
      const width = ((state.end - state.start) / state.duration) * 100;
      selection.style.left = `${left}%`;
      selection.style.width = `${Math.max(0.5, width)}%`;
      handleStart.style.left = `${left}%`;
      handleEnd.style.left = `${(state.end / state.duration) * 100}%`;
    }
    if (state.duration) {
      $('#trim-start').value = Number(state.start.toFixed(3));
      $('#trim-end').value = Number(state.end.toFixed(3));
    }
    updatePlayhead();
    state.onChange?.({
      start: state.start,
      end: state.end,
      duration: state.duration,
      dirty: state.dirty,
      hasFile: Boolean(state.file)
    });
  };

  const markDirty = () => {
    state.dirty = true;
  };

  const pause = () => {
    video.pause();
    setPlayUi(false);
  };

  const play = async () => {
    if (!state.file || !state.duration) return;
    const within = video.currentTime >= state.start && video.currentTime < state.end - 0.1;
    try {
      if (!within) video.currentTime = state.start;
      await video.play();
      setPlayUi(true);
    } catch {
      setPlayUi(false);
    }
  };

  const togglePlay = () => {
    if (!state.file) {
      setStatus('请先选择或载入原片');
      return;
    }
    if (state.playing && !video.paused) pause();
    else void play();
  };

  const timeFromPointer = (clientX) => {
    const rect = track.getBoundingClientRect();
    if (!rect.width || !state.duration) return 0;
    return clamp((clientX - rect.left) / rect.width, 0, 1) * state.duration;
  };

  const applyDrag = (clientX) => {
    if (!state.drag || !state.duration) return;
    const time = timeFromPointer(clientX);
    if (state.drag === 'start') {
      const maxStart = Math.max(0, state.end - 0.2);
      state.start = clamp(time, Math.max(0, state.end - MAX_CLIP_SECONDS), maxStart);
      try { video.currentTime = state.start; } catch { /* ignore */ }
    } else if (state.drag === 'end') {
      const minEnd = Math.min(state.duration, state.start + 0.2);
      state.end = clamp(time, minEnd, Math.min(state.duration, state.start + MAX_CLIP_SECONDS));
      try { video.currentTime = Math.max(state.start, state.end - 0.05); } catch { /* ignore */ }
    } else if (state.drag === 'move') {
      const span = state.dragSpan;
      let nextStart = time - state.dragOffset;
      nextStart = clamp(nextStart, 0, Math.max(0, state.duration - span));
      state.start = nextStart;
      state.end = nextStart + span;
      try { video.currentTime = state.start; } catch { /* ignore */ }
    }
    markDirty();
    sync();
  };

  const stopDrag = () => {
    if (!state.drag) return;
    state.drag = null;
    timeline.classList.remove('is-dragging');
    window.removeEventListener('pointermove', onPointerMove);
    window.removeEventListener('pointerup', stopDrag);
    window.removeEventListener('pointercancel', stopDrag);
  };

  const onPointerMove = (event) => applyDrag(event.clientX);

  const beginDrag = (mode, event) => {
    if (!state.file || !state.duration) return;
    event.preventDefault();
    event.stopPropagation();
    pause();
    state.drag = mode;
    state.dragSpan = state.end - state.start;
    if (mode === 'move') state.dragOffset = timeFromPointer(event.clientX) - state.start;
    timeline.classList.add('is-dragging');
    window.addEventListener('pointermove', onPointerMove);
    window.addEventListener('pointerup', stopDrag);
    window.addEventListener('pointercancel', stopDrag);
    applyDrag(event.clientX);
  };

  const onTimelinePointerDown = (event) => {
    if (!state.file || !state.duration) return;
    if (event.target.closest('.trim-handle')) return;
    const time = timeFromPointer(event.clientX);
    const distStart = Math.abs(time - state.start);
    const distEnd = Math.abs(time - state.end);
    if (time >= state.start && time <= state.end && distStart > 0.15 && distEnd > 0.15) {
      beginDrag('move', event);
      return;
    }
    beginDrag(distStart <= distEnd ? 'start' : 'end', event);
  };

  const onTimeUpdate = () => {
    updatePlayhead();
    if (!video.paused && video.currentTime >= state.end - 0.01) {
      pause();
      try { video.currentTime = state.start; } catch { /* ignore */ }
      updatePlayhead();
    }
  };

  handleStart.addEventListener('pointerdown', (event) => beginDrag('start', event));
  handleEnd.addEventListener('pointerdown', (event) => beginDrag('end', event));
  timeline.addEventListener('pointerdown', onTimelinePointerDown);
  playToggle.addEventListener('click', togglePlay);
  video.addEventListener('timeupdate', onTimeUpdate);
  video.addEventListener('play', () => setPlayUi(true));
  video.addEventListener('pause', () => setPlayUi(false));
  const adjust = (edge, value) => {
    if (!state.duration) return;
    pause();
    if (edge === 'start') state.start = clamp(value, 0, Math.max(0, state.end - .2));
    else state.end = clamp(value, Math.min(state.duration, state.start + .2), state.duration);
    video.currentTime = edge === 'start' ? state.start : Math.max(state.start, state.end - .05);
    markDirty();
    sync();
  };
  for (const edge of ['start', 'end']) {
    const input = $('#trim-' + edge);
    input.onchange = () => { if (input.value !== '') adjust(edge, input.valueAsNumber); };
    $('#trim-handle-' + edge).onkeydown = e => {
      if (!['ArrowLeft', 'ArrowRight'].includes(e.key)) return;
      e.preventDefault();
      adjust(edge, state[edge] + (e.key === 'ArrowLeft' ? -.1 : .1));
    };
  }
  $('#trim-reset').onclick = () => { state.start = 0; adjust('end', state.duration); video.currentTime = 0; };
  let frame;
  const tick = () => {
    onTimeUpdate();
    if (!video.paused) frame = requestAnimationFrame(tick);
  };
  video.onplaying = () => { cancelAnimationFrame(frame); tick(); };
  video.onpause = () => cancelAnimationFrame(frame);
  setPlayUi(false);
  sync();

  return {
    pause,
    setStatus,
    onChange(handler) { state.onChange = handler; },
    hasFile() { return Boolean(state.file); },
    isDirty() { return state.dirty; },
    getRange() {
      normalize();
      return {
        start: state.start,
        end: state.end,
        duration: Number((state.end - state.start).toFixed(2)),
        sourceDuration: state.duration,
        file: state.file
      };
    },
    markApplied() {
      state.appliedStart = state.start;
      state.appliedEnd = state.end;
      state.dirty = false;
      sync();
    },
    clear() {
      video.onloadedmetadata = video.onerror = null;
      $('#trim-apply').disabled = $('#trim-start').disabled = $('#trim-end').disabled = true;
      pause();
      stopDrag();
      if (state.objectUrl) URL.revokeObjectURL(state.objectUrl);
      state.file = null;
      state.objectUrl = null;
      state.duration = 0;
      state.start = 0;
      state.end = MAX_CLIP_SECONDS;
      state.dirty = false;
      video.removeAttribute('src');
      video.load();
      setStatus('拖入或选择视频后，在时间轴上调整选区');
      sync();
    },
    loadFile(source, {duration, start, end}) {
      this.clear();
      const local = source instanceof Blob;
      state.file = source;
      state.objectUrl = local ? URL.createObjectURL(source) : null;
      $('#trim-start').value = $('#trim-end').value = '';
      setStatus('正在读取原件…');
      const fail = () => {
        $('#trim-apply').disabled = $('#trim-start').disabled = $('#trim-end').disabled = true;
        setStatus('浏览器无法预览这个格式。请换用兼容的文件，或关闭剪辑后直接上传。');
      };
      video.onerror = fail;
      video.onloadedmetadata = () => {
        const total = Number(duration) || video.duration;
        if (!Number.isFinite(total) || total <= 0) return fail();
        state.duration = total;
        state.start = Number(start) || 0;
        state.end = Number(end) || total;
        normalize();
        video.currentTime = state.start;
        sync();
        $('#trim-apply').disabled = $('#trim-start').disabled = $('#trim-end').disabled = false;
        setStatus('拖动蓝色手柄调整起点和终点，拖动中间选区可整体移动。');
      };
      video.src = state.objectUrl || source;
      video.load();
    }
  };
}
return createWorkspace;
})();
