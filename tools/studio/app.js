'use strict';
const icons = {
  book:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"><path d="M12 6Q8 3 2 5v14q5-2 10 1 5-3 10-1V5q-6-2-10 1v14"/></svg>',
  image:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="3" y="4" width="18" height="16" rx="2"/><circle cx="15.5" cy="9" r="1.6"/><path d="m3 16 5-5 7 7 3-3 3 3"/></svg>',
  library:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="3" y="4" width="7" height="7" rx="1.5"/><rect x="14" y="4" width="7" height="7" rx="1.5"/><rect x="3" y="14" width="7" height="7" rx="1.5"/><rect x="14" y="14" width="7" height="7" rx="1.5"/></svg>',
  device:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="5" y="3" width="14" height="18" rx="2"/><path d="M8 6h8M8 17h8M9 11h6"/></svg>',
  refresh:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M20 11a8 8 0 0 0-14.7-3.9L4 9"/><path d="M4 5v4h4M4 13a8 8 0 0 0 14.7 3.9L20 15"/><path d="M20 19v-4h-4"/></svg>',
  plus:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 5v14M5 12h14"/></svg>',
  search:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><circle cx="10.8" cy="10.8" r="6.8"/><path d="m16 16 4.5 4.5"/></svg>',
  play:'<svg viewBox="0 0 24 24" fill="currentColor"><path d="m8 5 11 7-11 7V5Z"/></svg>',
  pause:'<svg viewBox="0 0 24 24" fill="currentColor"><path d="M7 5h3.5v14H7V5Zm6.5 0H17v14h-3.5V5Z"/></svg>',
  edit:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m4 16.5-.7 3.7 3.7-.7L18.7 7.8a2.6 2.6 0 0 0-3.7-3.7L4 16.5Z"/><path d="m13.5 6.5 4 4"/></svg>',
  close:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="m6 6 12 12M18 6 6 18"/></svg>',
  upload:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M12 16V4m0 0 4.5 4.5M12 4 7.5 8.5"/><path d="M5 14v4.5A1.5 1.5 0 0 0 6.5 20h11a1.5 1.5 0 0 0 1.5-1.5V14"/></svg>',
  info:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><circle cx="12" cy="12" r="9"/><path d="M12 10v6M12 7h.01"/></svg>',
  mic:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6"><rect x="8" y="3" width="8" height="12" rx="4"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3M9 21h6"/></svg>',
  music:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M8 18V6l12-3v12"/><ellipse cx="5" cy="18" rx="3" ry="2.5"/><ellipse cx="17" cy="15" rx="3" ry="2.5"/></svg>',
  cut:'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><circle cx="6" cy="6" r="3"/><circle cx="6" cy="18" r="3"/><path d="M8 8l13 12M8 16L21 4"/></svg>'
};
const MAX_MEDIA_SECONDS = 60;
function encodePcmWav(samples, sampleRate) {
  const buffer = new ArrayBuffer(44 + samples.length * 2);
  const view = new DataView(buffer);
  const put = (offset, value) => [...value].forEach((char, index) => view.setUint8(offset + index, char.charCodeAt(0)));
  put(0, 'RIFF'); view.setUint32(4, 36 + samples.length * 2, true); put(8, 'WAVE'); put(12, 'fmt ');
  view.setUint32(16, 16, true); view.setUint16(20, 1, true); view.setUint16(22, 1, true);
  view.setUint32(24, sampleRate, true); view.setUint32(28, sampleRate * 2, true);
  view.setUint16(32, 2, true); view.setUint16(34, 16, true); put(36, 'data'); view.setUint32(40, samples.length * 2, true);
  samples.forEach((sample, index) => view.setInt16(44 + index * 2, Math.max(-1, Math.min(1, sample)) * 0x7fff, true));
  return new Blob([buffer], {type:'audio/wav'});
}

async function toVoiceWav(blob) {
  const AudioContextClass = window.AudioContext || window.webkitAudioContext;
  if (!AudioContextClass) throw new Error('当前浏览器不支持音频转换');
  const context = new AudioContextClass();
  try {
    const decoded = await context.decodeAudioData(await blob.arrayBuffer());
    const channels = Array.from({length: decoded.numberOfChannels}, (_, index) => decoded.getChannelData(index));
    const targetRate = 16000;
    const targetLength = Math.min(MAX_MEDIA_SECONDS * targetRate, Math.max(1, Math.round(channels[0].length * targetRate / decoded.sampleRate)));
    const samples = new Float32Array(targetLength);
    for (let index = 0; index < targetLength; index++) {
      const position = index * decoded.sampleRate / targetRate;
      const left = Math.floor(position);
      const right = Math.min(channels[0].length - 1, left + 1);
      const mix = position - left;
      let value = 0;
      for (const channel of channels) value += channel[left] * (1 - mix) + channel[right] * mix;
      samples[index] = value / channels.length;
    }
    return encodePcmWav(samples, targetRate);
  } finally {
    await context.close().catch(() => {});
  }
}
const $ = id => document.getElementById(id);
const make = (kind, text='', cls='') => {
  const node = document.createElement(kind);
  node.className = cls;
  node.textContent = text;
  return node;
};
const headers = {'X-BabyBox-Studio':'1'};
const kinds = {video:'视频', music:'音乐', image:'图片', voice:'语音'};
const icon = key => {
  const node = make('span');
  node.innerHTML = icons[key];
  node.setAttribute('aria-hidden', 'true');
  return node;
};
for (const node of document.querySelectorAll('[data-icon]')) node.innerHTML = icons[node.dataset.icon];
const workspace = window.createWorkspace();
let library = [], view = 'all', filter = 'all', pageSize = 36;
let editing, cutting, rows = [], waiting = false, offline = false;
function notice(message) {
  const toast = make('div',message,'toast');
  $('toast-region').replaceChildren(toast);
  setTimeout(()=>toast.remove(),4000);
}
function duration(seconds) {
  const s = Math.floor(seconds), pad = n=>String(n).padStart(2,'0');
  return (s>=3600 ? Math.floor(s/3600)+':' : '') + pad(Math.floor(s/60)%60)+':'+pad(s%60);
}
function button(text, key, click) {
  const node = make('button', text, 'small-button');
  node.type = 'button';
  node.prepend(icon(key));
  node.onclick = click;
  return node;
}
function enabled(item) { return item.enabled===undefined || !!item.enabled; }
function audioCover(cover, kind, audio) {
  if (!audio || !/^[0-9a-f]{96}$/.test(audio.peaks)) {
    const glyph = icon(kind==='voice'?'mic':'music');
    glyph.className='asset-glyph';
    cover.append(glyph);
    return;
  }
  cover.classList.add('audio-cover');
  const wave = make('div','','asset-wave');
  wave.setAttribute('aria-hidden','true');
  const levels = audio.peaks.match(/../g).map(hex=>parseInt(hex,16));
  const scale = Math.max(1,...levels);
  for(const level of levels) {
    const bar = make('i');
    bar.style.height = (100*level/scale)+'%';
    wave.append(bar);
  }
  cover.append(wave);
  if(kind==='voice' && audio.text) {
    const text = make('p',audio.text,'asset-transcript');
    text.title = audio.text;
    cover.append(text);
  }
}
function card(entry) {
  const kind = entry.kind || 'video';
  const item = make('article','','asset-card');
  const cover = make('div','','asset-cover tone-'+({music:'amber',voice:'coral',video:'cyan',image:'mint'})[kind]);
  if(kind==='video'||kind==='image') {
    const img = make('img');
    img.alt=entry.name; img.loading='lazy'; img.src='/api/thumb/'+Number(entry.id);
    cover.classList.add('has-media');
    cover.append(img);
  } else {
    audioCover(cover,kind,entry.audio);
  }
  const status = make('span',enabled(entry)?'可点播':'暂停点播','asset-status'+(enabled(entry)?'':' off'));
  status.prepend(make('i','','status-dot'));
  const badge = entry.audio ? kinds[kind]+' · '+entry.audio.format : kinds[kind];
  cover.append(make('span',badge,'asset-badge'),status);
  const body = make('div','','asset-body'), title = make('h2',entry.name,'asset-title');
  const line = make('div','','asset-title-row'), actions = make('div','','asset-actions');
  title.title=entry.name;
  line.append(title);
  if(kind!=='image') {
    const length = entry.audio ? entry.audio.ms/1000 : entry.seconds;
    line.append(make('span',length<1&&entry.audio ? '< 1 秒' : duration(length),'asset-duration'));
  }
  actions.append(button('编辑','edit',()=>openEditor(entry)));
  if(entry.source) {
    const control = previewButton(entry);
    const trigger = control.querySelector('button') || control;
    trigger.classList.add('primary-small');
    cover.onclick=()=>trigger.click();
    cover.classList.add('available');
    actions.append(control);
  }
  body.append(line,make('p',entry.tags||'暂无描述','asset-meta'),actions);
  item.append(cover,body);
  return item;
}
function summarize(current) {
  const live = current.filter(enabled).length;
  const imageCount = current.filter(x=>x.kind==='image').length;
  const seconds = current.reduce((n,x)=>n+(Number(x.seconds)||0),0);
  const summary = [];
  if (imageCount) summary.push(imageCount+' 张图片');
  if (seconds) summary.push('音视频时长 '+duration(seconds));
  $('metrics').textContent=offline?'连接中断，正在显示上次读取的内容':
    summary.join('　·　') || (current.length?'共 '+current.length+' 条':'给宝宝挑点喜欢的内容吧');
  $('count-all').textContent=String(current.length);
  $('count-on').textContent=String(live);
  $('count-off').textContent=String(current.length-live);
}
function emptyLibrary(filtered) {
  const panel = make('div','','empty-state');
  if (!offline && !filtered) {
    const train = make('img');
    train.src='/assets/train.png';
    train.alt='';
    panel.append(train);
  }
  panel.append(make('h2', offline?'连接中断':filtered?'没有匹配的素材':'还没有'+(kinds[view]||'素材')));
  panel.append(make('p', offline?'请检查家庭网络后刷新。':filtered?'换个关键词或筛选条件试试。':
    '添加素材后，就能在这里预览和管理。'));
  return panel;
}
const journal = createJournal({$, make});
function render() {
  const learning = view==='learning';
  $('library-panel').classList.toggle('active-view', !learning);
  $('practice').classList.toggle('active-view', learning);
  $('refresh-button').setAttribute('aria-label', learning?'刷新识字进度':'刷新素材库');
  $('page-title').textContent=learning?'识字进度':kinds[view] || '素材库';
  for (const node of document.querySelectorAll('[data-view]')) {
    const selected = node.dataset.view === view;
    node.classList.toggle('active', selected);
    if (selected) node.setAttribute('aria-current', 'page');
    else node.removeAttribute('aria-current');
  }
  if (learning) return;
  const current = library.filter(x=>view==='all' || (x.kind||'video')===view);
  const query = $('query').value.trim().toLowerCase();
  const found = current.filter(x=>(filter==='all'||enabled(x)===(filter==='on')) &&
    (x.name+' '+x.tags).toLowerCase().includes(query));
  summarize(current);
  for (const node of document.querySelectorAll('[data-filter]')) {
    const selected = node.dataset.filter===filter;
    node.classList.toggle('active',selected);
    node.setAttribute('aria-pressed',String(selected));
  }
  $('gallery').replaceChildren(...found.slice(0,pageSize).map(card));
  if (activeAudio && !activeAudio.controls.isConnected) stopAudio();
  $('more').hidden=found.length<=pageSize;
  if(!found.length) $('gallery').append(emptyLibrary(Boolean(query)||filter!=='all'));
}
let previewTimer;
function watchPreviews(attempt=0) {
  clearTimeout(previewTimer);
  const pending = library.some(x=>(x.kind==='voice'||x.kind==='music') && (!x.audio||x.audioPending));
  if(!pending || attempt>=8 || offline) return;
  previewTimer = setTimeout(async ()=>{
    if(document.hidden || document.querySelector('dialog[open]') || waiting || $('refresh-button').disabled) {
      watchPreviews(attempt+1);
      return;
    }
    const previous = library;
    try {
      const response = await fetch('/api/videos',{cache:'no-store'});
      if(!response.ok) return;
      const rows = await response.json();
      if(previous!==library || document.querySelector('dialog[open]')) return;
      const fresh = new Map(rows.filter(row=>row.audio).map(row=>[row.id,row]));
      let changed = false;
      library = previous.map(entry=>{
        const update = fresh.get(entry.id);
        if(!update || (entry.audio && entry.audioPending===update.audioPending)) return entry;
        changed = true;
        return {...entry,audio:update.audio,audioPending:update.audioPending};
      });
      if(changed) render();
    } catch {
      // The full library remains usable when a background refresh fails.
    } finally {
      watchPreviews(attempt+1);
    }
  },Math.min(2000*(attempt+1),15000));
}
function showAll() {
  view=filter='all'; $('query').value=''; pageSize=36; render(); watchPreviews();
}
async function refresh() {
  if(view==='learning') return journal.refresh();
  $('refresh-button').disabled=true;
  try {
    const result=await fetch('/api/videos',{cache:'no-store'});
    if(!result.ok) throw Error();
    const entries=await result.json();
    if(!Array.isArray(entries)) throw Error();
    library=entries; offline=false;
  } catch {
    offline=true;
    notice('暂时无法连接，请检查家庭网络后刷新。');
  } finally {
    $('status').textContent=offline?'连接中断':'家庭素材库已连接';
    $('refresh-button').disabled=false;
    render(); watchPreviews();
  }
}
function fields(parent, entry, kind) {
  function input(label, key, value, length) {
    const node=make('label',label,'field-label '+(key==='tags'||!kind?'wide':''));
    const box=make('input','','text-input');
    box.name=key; box.value=value; box.maxLength=length;
    box.required=key==='name';
    if(key==='tags') box.placeholder='比如，小火车穿过树林，又叫呜呜车';
    node.append(box); parent.append(node);
    return box;
  }
  parent.replaceChildren();
  const name=input('标题','name',entry.name,100);
  if(kind) {
    const label=make('label','素材类型','field-label');
    const select=make('select','','text-input');
    select.name='kind';
    for(const key of (kind==='video'||kind==='image'?[kind]:['music','voice'])) select.add(new Option(kinds[key],key));
    select.value=kind;
    label.append(select); parent.append(label);
  }
  const tags=input('内容描述和别名','tags',entry.tags||'',500);
  return {name,tags,kind:parent.querySelector('select')};
}
function metadata(boxes) {
  const name=boxes.name.value.trim();
  if (!name) {boxes.name.focus(); throw Error('请填写标题');}
  return {name,tags:boxes.tags.value.trim(),kind:boxes.kind?.value};
}
function lock(dialog,busy) {
  waiting=busy;
  dialog.querySelectorAll('button,input,textarea,select').forEach(node=>{node.disabled=busy;});
}
async function write(path,method,values) {
  const result=await fetch(path,{method,headers:{...headers,'Content-Type':'application/json'},body:JSON.stringify(values)});
  if(!result.ok) throw Error('保存失败，请检查选区、标题或网络后重试。');
  return result.json();
}
function openEditor(entry) {
  stopAudio();
  editing={entry, boxes:fields($('edit-fields'),entry)};
  $('enabled').checked=enabled(entry);
  $('edit-cut').hidden=!entry.source || (entry.kind || 'video') !== 'video';
  $('no-source').hidden=!!entry.source;
  $('issue').textContent='';
  $('edit').showModal();
}
$('metadata').onsubmit=async e=>{
  e.preventDefault();
  const {entry,boxes}=editing;
  try {
    const data=metadata(boxes);
    if($('enabled').checked!==enabled(entry)) data.enabled=$('enabled').checked;
    lock($('edit'),true);
    const updated=await write('/api/videos/'+Number(entry.id),'PATCH',data);
    library=library.map(x=>x.id===updated.id?{...x,...updated}:x);
    render(); $('edit').close(); notice('修改已保存');
  } catch(error) { $('issue').textContent=error.message; }
  finally {lock($('edit'),false);}
};
$('edit-cut').onclick=()=>openCut({...editing.entry,name:editing.boxes.name.value,tags:editing.boxes.tags.value});
// One player stays connected across waveform refreshes. Never fetch a source
// until a parent presses play, including for unpublished device recordings.
const player = $('preview-audio');
let activeAudio, endTimer;

function setPlayback(controls, playing) {
  const trigger = controls.querySelector('button');
  const label = playing ? '暂停' : '播放';
  if (trigger.textContent !== label) trigger.replaceChildren(icon(playing ? 'pause' : 'play'), label);
  trigger.setAttribute('aria-pressed', String(playing));
}

function stopAudio() {
  if (!activeAudio) return;
  clearTimeout(endTimer);
  const {controls, url} = activeAudio;
  activeAudio = null;
  player.pause();
  player.removeAttribute('src');
  player.load();
  if (url) URL.revokeObjectURL(url);
  setPlayback(controls, false);
  controls.querySelector('.audio-progress').hidden = true;
}

function updateAudio() {
  if (!activeAudio) return;
  const {controls, start, end} = activeAudio;
  const length = Math.min(player.duration, end) - start;
  setPlayback(controls, !player.paused);
  if (!Number.isFinite(length) || length <= 0) return;
  const elapsed = Math.min(length, Math.max(0, player.currentTime - start));
  const seek = controls.querySelector('input');
  seek.max = length;
  seek.value = elapsed;
  seek.setAttribute('aria-valuetext',duration(elapsed)+' / '+duration(length));
  controls.querySelector('output').textContent = duration(elapsed);
  controls.querySelector('.audio-progress').hidden = false;
}

function checkBounds() {
  clearTimeout(endTimer);
  if (!activeAudio) return;
  const {start, end} = activeAudio;
  if (player.ended || player.currentTime >= end) {
    player.pause();
    player.currentTime = start;
  } else if (!player.paused && end < player.duration) {
    endTimer = setTimeout(checkBounds, Math.max(20, (end - player.currentTime)*1000));
  }
  updateAudio();
}
for (const event of ['playing', 'seeked', 'ended']) player.addEventListener(event, checkBounds);
for (const event of ['loadedmetadata', 'pause', 'timeupdate']) player.addEventListener(event, updateAudio);

function playbackError() {
  if (!activeAudio) return;
  const local = Boolean(activeAudio.url);
  stopAudio();
  const message = '无法播放，请检查音频格式或网络连接。';
  if (local) $('summary').textContent = message;
  else notice(message);
}
player.addEventListener('error', () => {
  if (player.error) playbackError();
});

function toggleAudio(entry, key, controls) {
  if (activeAudio?.key !== key) {
    stopAudio();
    const url = entry.file ? URL.createObjectURL(entry.file) : null;
    const start = Number(entry.start) || 0;
    const end = Number(entry.end) || Infinity;
    activeAudio = {key, controls, start, end, url};
    player.src = url || '/api/source/'+Number(entry.id);
    if (start) player.currentTime = start;
  } else if (!player.paused) {
    player.pause();
    return;
  }
  const current = activeAudio;
  player.play().catch(error=>{
    if (activeAudio !== current || error.name==='AbortError') return;
    playbackError();
  });
  updateAudio();
}

function audioControls(entry) {
  const key = entry.file || entry.id;
  if (activeAudio?.key === key) return activeAudio.controls;
  const controls = make('div','','audio-controls');
  const toggle = button('播放','play',()=>toggleAudio(entry, key, controls));
  toggle.dataset.play = '';
  toggle.setAttribute('aria-pressed','false');
  const progress = make('div','','audio-progress');
  progress.hidden = true;
  const seek = make('input');
  seek.type = 'range';
  seek.min = 0; seek.step = '0.01';
  seek.setAttribute('aria-label','播放进度');
  seek.oninput = ()=>{
    if (activeAudio?.key !== key) return;
    player.currentTime = activeAudio.start + seek.valueAsNumber;
    updateAudio();
  };
  progress.append(seek,make('output'));
  controls.append(toggle,progress);
  return controls;
}
window.addEventListener('pagehide',stopAudio);

function previewButton(entry) {
  const kind=entry.file ? entry.boxes.kind.value : entry.kind || 'video';
  if (kind==='image') return button('查看图片','image',()=>openPhoto(entry));
  if (kind!=='video') return audioControls(entry);
  const cut = button('预览和剪辑','cut',()=>openCut(entry));
  cut.dataset.cut = entry.id || '';
  return cut;
}
function openPhoto(entry) {
  stopAudio();
  const dialog=$('photo'), image=dialog.querySelector('img'), toggle=$('photo-toggle');
  const url=entry.file ? URL.createObjectURL(entry.file) : '/api/source/'+Number(entry.id);
  function display(square) {
    image.classList.toggle('original',!square);
    toggle.textContent=square?'查看原图':'查看设备画面';
    $('photo-status').textContent=square?'盒子上会显示图片中央的正方形区域。':(entry.file?'上传后会保留原图。':'原图保存在家庭素材库。');
  }
  image.alt=entry.file ? entry.boxes.name.value : entry.name;
  toggle.hidden=false;
  toggle.onclick=()=>display(image.classList.contains('original'));
  image.onerror=()=>{
    toggle.hidden=true;
    $('photo-status').textContent='图片读取失败，请检查图片格式。';
  };
  dialog.onclose=()=>{
    image.onerror=null;
    image.removeAttribute('src');
    if(entry.file) URL.revokeObjectURL(url);
  };
  display(false);
  image.src=url;
  dialog.showModal();
}
function openCut(entry) {
  const local=!!entry.file;
  const kind=local?entry.boxes.kind.value:entry.kind||'video';
  if (kind !== 'video') return;
  stopAudio();
  const start=local?entry.range?.start:Number(entry.start)||0;
  const end=local?entry.range?.end:entry.end??start+Number(entry.seconds);
  const boxes=local?null:fields($('cut-fields'),{...entry,name:(entry.name.slice(0,94)+' · 片段')},kind);
  if(local) $('cut-fields').replaceChildren();
  cutting={entry,boxes};
  $('cut-title').textContent=local?'预览和剪辑':'剪辑原件 · 另存新素材';
  $('trim-apply').textContent=local?'确认选区':enabled(entry)?'另存并发布':'另存并暂停点播';
  $('cut').showModal();
  workspace.loadFile(local?entry.file:'/api/source/'+Number(entry.id),{duration:entry.duration,start,end});
}
$('cut').onclose=()=>{if (!$('cut').open) workspace.clear();};
$('trim-form').onsubmit=async e=>{
  e.preventDefault();
  workspace.pause();
  const {entry,boxes}=cutting;
  const range=workspace.getRange();
  const start=Number(range.start.toFixed(3)), end=Number(range.end.toFixed(3));
  if(entry.file) {
    entry.range=start===0 && end>=range.sourceDuration-.001?null:{start,end};
    entry.trim.textContent=entry.range?'选区 '+start+' – '+end+' 秒 · 修改':'预览和剪辑';
    $('cut').close();
    return;
  }
  try {
    const values={...metadata(boxes),start,end};
    lock($('cut'),true);
    $('trim-status').textContent='正在剪辑并另存，请保持页面打开。';
    const item=await write('/api/clip/'+Number(entry.id),'POST',values);
    library=[item,...library]; showAll();
    $('cut').close();
    notice(enabled(item)?'已另存新素材，原件保持不变':'已另存，片段保持暂停点播');
  } catch(error) {$('trim-status').textContent=error.message;}
  finally {lock($('cut'),false);}
};
function fileKind(file) {
  if (file.type.startsWith('image/') || /\.(png|jpe?g|webp)$/i.test(file.name)) return 'image';
  if (file.type.startsWith('audio/') || /\.(wav|m4a|aac|mp3|flac|opus|ogg)$/i.test(file.name))
    return view==='voice'?'voice':'music';
  return 'video';
}
function prepare(files,override) {
  if (!files.length || waiting || document.querySelector('dialog[open]')) return;
  stopAudio();
  rows=Array.from(files,file=>{
    const node=make('section'), status=make('small',file.name+' · '+(file.size/1048576).toFixed(1)+' MB');
    const group=make('div','','form-grid');
    const kind=override || fileKind(file);
    const boxes=fields(group,{name:file.name.replace(/\.[^.]+$/,'').slice(0,100)},kind);
    const row={file,node,status,boxes,done:false};
    row.trim=previewButton(row);
    node.append(status,group,row.trim);
    return row;
  });
  $('queue').replaceChildren(...rows.map(row=>row.node));
  $('summary').textContent='共 '+rows.length+' 条，将依次上传并转码。';
  $('send').textContent='开始上传';
  $('batch').showModal();
  if(rows.length===1 && rows[0].boxes.kind.value==='video') openCut(rows[0]);
}
function uploadError(status, kind) {
  if(status===409) return '其他素材正在转码，请稍后重试。';
  if(status===507) return '素材库空间不足。';
  if(status===413) return kind==='image'?'图片不能超过 24 MB。':'文件过大，请缩短后重试。';
  if(kind==='image' && status===400) return '请选择不超过 2500 万像素的 JPEG、PNG 或 WebP 静态图片。';
  return kind==='video' ? '导入失败，请检查文件格式或选区。' : '导入失败，请检查文件格式。';
}
function send(row,prefix) {
  return new Promise((resolve,reject)=>{
    if(row.boxes.kind.value==='image' && row.file.size>24 * 1024 * 1024)
      return reject(Error(uploadError(413,'image')));
    const req=new XMLHttpRequest(), body=new URLSearchParams({...metadata(row.boxes),...row.range});
    req.open('PUT','/api/videos?'+body);
    Object.entries(headers).forEach(([k,v])=>req.setRequestHeader(k,v));
    req.responseType='json';
    req.upload.onprogress=e=>{
      if(e.lengthComputable){
        const value=Math.round(100*e.loaded/e.total);
        $('progress').value=value;
        $('summary').textContent=prefix+'正在上传 '+value+'%';
      }
    };
    req.upload.onload=()=>{
      $('progress').removeAttribute('value');
      $('summary').textContent=prefix+'已上传，正在转码。请保持页面打开。';
    };
    req.onload=()=>{
      if (req.status>=200 && req.status<300 && Number.isInteger(req.response?.id)) resolve(req.response);
      else reject(Error(uploadError(req.status,row.boxes.kind.value)));
    };
    req.onerror=req.onabort=()=>reject(Error('连接中断，请稍后重试。'));
    req.send(row.file);
  });
}
$('uploads').onsubmit=async event=>{
  event.preventDefault();
  const pending=rows.filter(row=>!row.done);
  const missing=pending.find(row=>!row.boxes.name.value.trim());
  if (missing) {missing.boxes.name.focus();$('summary').textContent='请补充素材标题。';return;}
  stopAudio();
  lock($('batch'),true); $('progress').hidden=false;
  for (const [i,row] of pending.entries()) {
    const prefix=(i+1)+' / '+pending.length+' · ';
    $('summary').textContent=prefix+'正在上传'; $('progress').value=0;
    row.status.className='';row.status.textContent=row.file.name;
    row.node.scrollIntoView({block:'nearest'});
    try {
      const item=await send(row,prefix);
      library=[item,...library];
      row.done=true;row.status.textContent='已加入素材库';
    } catch(error) {row.status.className='error';row.status.textContent=row.file.name+' · '+error.message;}
  }
  lock($('batch'),false); $('progress').hidden=true;
  const failed=rows.filter(row=>!row.done);
  showAll();
  if (!failed.length) {
    $('batch').close();notice('已加入 '+rows.length+' 条素材');
  } else {
    $('summary').textContent=failed.length+' 条未完成。再次上传只会重试这些文件。';
    $('queue').replaceChildren(...failed.map(row=>row.node));
    $('send').textContent='重试未完成的文件';
  }
};
let recording;
function discardRecording() {
  const session=recording;
  recording=null;
  if (!session) return;
  clearInterval(session.timer);
  session.stream?.getTracks().forEach(track=>track.stop());
}
$('record').onclose=discardRecording;
window.addEventListener('pagehide',discardRecording);
$('quick-add-voice-button').onclick=async()=>{
  stopAudio();
  const session={};
  recording=session;
  const dialog=$('record'), status=$('recording-status'), stop=$('record-audio-button');
  stop.disabled=true; stop.textContent='准备录音';
  status.textContent='请允许使用麦克风。录完可试听，确认后再上传。';
  dialog.showModal();
  try {
    const stream=await navigator.mediaDevices.getUserMedia({audio:true});
    if(recording!==session || !dialog.open) {stream.getTracks().forEach(t=>t.stop());return;}
    session.stream=stream;
    const parts=[];
    const mimeType=['audio/webm;codecs=opus','audio/webm','audio/mp4'].find(type=>MediaRecorder.isTypeSupported(type));
    const recorder=new MediaRecorder(stream,mimeType?{mimeType}:undefined);
    recorder.ondataavailable=e=>{if(e.data.size) parts.push(e.data);};
    recorder.onstop=async()=>{
      clearInterval(session.timer);
      stream.getTracks().forEach(t=>t.stop());
      if(recording!==session) return;
      status.textContent='正在整理录音…'; stop.disabled=true;
      try {
        const wav=await toVoiceWav(new Blob(parts,{type:recorder.mimeType}));
        if(recording!==session || !dialog.open) return;
        dialog.close();
        prepare([new File([wav],'家庭录音 '+new Date().toLocaleString('zh-CN')+'.wav',{type:'audio/wav'})],'voice');
      } catch {status.textContent='录音过短或无法读取，请关闭后重试。';}
    };
    recorder.start(1000); stop.textContent='停止录音'; stop.disabled=false;
    stop.onclick=()=>{stop.disabled=true; if(recorder.state==='recording') recorder.stop();};
    const began=Date.now();
    status.textContent='正在录音，最长 60 秒';
    session.timer=setInterval(()=>{
      const elapsed=Math.floor((Date.now()-began)/1000);
      status.textContent='正在录音 '+duration(elapsed)+' / 01:00';
      if(elapsed>=60) stop.click();
    },250);
  } catch {discardRecording();status.textContent='无法使用麦克风。请允许录音权限，或直接上传录音文件。';}
};
for(const dlg of document.querySelectorAll('dialog')){
  dlg.oncancel=e=>{if(waiting)e.preventDefault();};
  dlg.querySelectorAll('[data-close]').forEach(btn=>{btn.onclick=()=>dlg.close();});
}
function navigate(next) {
  stopAudio();
  const previous = view;
  view=next; filter='all'; pageSize=36; $('query').value=''; render();
  if (next==='learning') journal.refresh();
  else if (previous==='learning') { journal.close(); refresh(); }
}
for(const node of document.querySelectorAll('[data-view]')) node.onclick=()=>{
  const next=node.dataset.view;
  history.replaceState(null, '', location.pathname + location.search + (next==='learning'?'#learning':''));
  navigate(next);
};
window.addEventListener('hashchange', ()=>navigate(location.hash==='#learning'?'learning':'all'));
for(const node of document.querySelectorAll('[data-filter]')) node.onclick=()=>{
  filter=node.dataset.filter; pageSize=36; render();
};
$('batch').onclose=()=>{if ($('batch').open) return; stopAudio(); rows=[];$('queue').replaceChildren();};
$('add-asset-button').onclick=()=>$('picker').click();
$('picker').onchange=e=>{prepare(e.target.files);e.target.value='';};
$('query').oninput=()=>{pageSize=36;render();};
$('more').onclick=()=>{pageSize+=36;render();};
$('refresh-button').onclick=refresh;
const drop=$('library-ingest-drop');
for (const event of ['dragover','drop']) window.addEventListener(event,e=>e.preventDefault());
drop.ondragover=()=>drop.classList.add('dragover');
drop.ondragleave=()=>drop.classList.remove('dragover');
drop.ondrop=e=>{drop.classList.remove('dragover');prepare(e.dataTransfer.files);};
if(location.hash==='#learning') navigate('learning'); else refresh();
