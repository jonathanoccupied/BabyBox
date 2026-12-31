'use strict';

// Only fixed local samples can be previewed. Never interpolate endpoints or tokens.
(() => {
  const get = id => document.getElementById(id);
  const ai = {off:'未开启', deepseek:'DeepSeek', openai:'OpenAI', ollama:'Ollama',
    qwen:'通义千问', compatible:'OpenAI 兼容服务'};
  const voice = {off:'未开启', espeak:'eSpeak NG · 离线', piper:'Piper · 离线', doubao:'豆包 · 云端'};
  const asr = {off:'未开启', vosk:'Vosk · 离线', doubao:'豆包 · 云端'};
  const instructions = '将盒子和工作台连到同一家庭网络，再按部署指南完成配对。';
  const mode = get('mode');
  let current;

  function validate(data) {
    if (!data || typeof data.paired !== 'boolean' || typeof data.demo !== 'boolean') return false;
    return [[ai,data.ai],[voice,data.voice],[asr,data.asr]].every(([names, key]) =>
      typeof key === 'string' && Object.prototype.hasOwnProperty.call(names, key));
  }

  function privacy(data) {
    const notes = [];
    if (data.demo) notes.push('演示时仅使用测试素材。');
    if (data.asr === 'doubao') {
      notes.push('识别时会把语音发送给豆包，可能产生费用。');
      if (data.sound) {
        notes.push(data.sound.cloudPreviews?'已开启分段字幕，同一段话可能发送并计费多次。':
          '只发送整句指令，旧固件若无法识别请先升级。');
        notes.push(data.sound.cloudMessages?'家庭留言也会发给豆包转写。':'家庭留言自动转写已关闭。');
      }
    }
    if (data.voice === 'doubao') notes.push('朗读时会把文字发送给豆包，可能产生费用。');
    if (data.ai !== 'off') notes.push('对话内容由配置的 '+ai[data.ai]+' 处理。');
    if (data.voice === 'off' && data.ai === 'off' && data.asr === 'off') notes.push('朗读、识别和 AI 对话均未开启。');
    else if (data.asr !== 'doubao' && ['piper','espeak'].includes(data.voice) && data.ai === 'off')
      notes.push('语音合成在本地运行，AI 对话已关闭。');
    return notes.join('');
  }

  let backupChoice, backupGeneration=0;
  const backupButton=get('backup-change'), backupStatus=get('backup-status');
  function resetBackup() {
    ++backupGeneration;
    backupChoice=null;
    get('recording-backup').hidden=true;
    backupButton.disabled=true;
  }
  async function requestBackup(body) {
    const call=++backupGeneration;
    backupButton.disabled=true;
    backupStatus.textContent=body?'正在保存…':'正在核对这台盒子的设置…';
    try {
      const options={signal:AbortSignal.timeout(6000), cache:'no-store'};
      if (body) Object.assign(options,{method:'PUT',body:JSON.stringify(body),
        headers:{'X-BabyBox-Studio':'1','Content-Type':'application/json'}});
      const reply=await fetch('/api/recording-backup',options);
      if (!reply.ok) throw new Error();
      const choice=await reply.json();
      if (call!==backupGeneration) return;
      if (choice.paired===false) return resetBackup();
      if (choice.paired!==true || typeof choice.enabled!=='boolean' || typeof choice.revision!=='string')
        throw new Error();
      get('recording-backup').hidden=false;
      backupChoice=choice;
      backupStatus.textContent=choice.enabled?'已开启。新备份默认仅家长可见。':'未开启。工作台不会保存新的设备留言。';
      backupButton.textContent=choice.enabled?'停止留言备份':'开启留言备份';
      backupButton.disabled=false;
    } catch {
      if (call!==backupGeneration) return;
      backupChoice=null;
      get('recording-backup').hidden=false;
      backupButton.textContent='未确认';
      backupStatus.textContent='设置可能已变化，请重新读取后再操作。';
    }
  }
  backupButton.onclick=()=>{
    if (!backupChoice || backupButton.disabled) return;
    if (!backupChoice.enabled && !window.confirm('将这台盒子已有和今后的留言都备份到家庭工作台？若已启用云端留言转写，录音还会发送给服务商，可能产生费用。请先确认录音者同意。')) return;
    requestBackup({revision:backupChoice.revision,enabled:!backupChoice.enabled});
  };

  function show(data) {
    const state = data.paired ? '已配对' : '未配对';
    mode.textContent=data.demo ? '演示模式' : state;
    mode.dataset.ready=String(data.paired && !data.demo);
    get('pair-state').textContent=state;
    get('ai-state').textContent=ai[data.ai];
    get('voice-state').textContent=voice[data.voice];
    get('asr-state').textContent=asr[data.asr];
    get('providers').hidden=false;
    get('setup-error').hidden=true;
    get('pair-guide').textContent=data.demo && data.voice === 'off'?'本机演示不支持设备配对。家庭同步请使用局域网版工作台。':
      data.demo?'当前为演示模式。正式使用时，请在家庭局域网中部署并配对。':
      data.paired?'已有设备配对。让盒子连接家庭网络，等待素材列表同步。':instructions;
    get('privacy-mode').textContent=privacy(data);
    if (data.demo) resetBackup();
    showSound(data);
  }

  const labels={gentle:"柔和",bright:"明快",calm:"沉稳"};
  const sources={default:"默认",locked:"部署端已锁定",saved:"已保存",external:"外部服务",unavailable:"已保存的声音缺失"};
  const preset=get('voice-preset'), phrase=get('voice-phrase'), audio=get('voice-audio');
  const preview=get('voice-preview'), save=get('voice-save'), check=get('voice-check');
  const feedback=get('voice-feedback'), speaker=get('voice-speaker');
  let active, job, clipURL;

  function stopAudio() {
    audio.pause();
    audio.removeAttribute('src');
    audio.hidden=true;
    if (clipURL) URL.revokeObjectURL(clipURL);
    clipURL=null;
  }

  function cancel() {
    job?.abort();
    job=null;
    stopAudio();
  }

  function controls() {
    if (!active) return;
    const busy=!!job;
    preview.disabled=preset.disabled=phrase.disabled=busy;
    speaker.disabled=busy || speaker.options.length<2;
    const sameVoice=!active.sound.speaker || active.sound.speaker===speaker.value;
    save.disabled=busy || active.sound.source==='locked' || (active.sound.preset===preset.value && sameVoice);
    check.textContent=job?.probe?'停止检查':'检查本地服务';
    check.disabled=busy && !job.probe;
    get('setup-retry').disabled=busy;
  }

  function displayStage(stage, state, text) {
    const target=get('check-'+stage);
    target.dataset.state=state;
    target.textContent=text;
  }

  function stageKind(data,stage) {
    if (data[stage]==='off') return 'off';
    if (stage==='ai') return data.sound.localChat?'local':'external';
    return data[stage]==='doubao'?'external':'local';
  }

  function showSound(data) {
    cancel();
    get('voice-lab').hidden=true;
    const sound=data.sound;
    if (!sound || typeof sound.localChat!=='boolean' ||
        !Object.hasOwn(sources,sound.source) || data.voice==='off') return;
    const local=data.voice!=='doubao';
    if (local && (!Object.hasOwn(labels,sound.preset) || sound.source==='external')) return;
    active=data;
    get('voice-lab').hidden=false;
    get('voice-picker').hidden=!local;
    feedback.textContent='';
    feedback.dataset.state='';
    if (local) {
      preset.value=sound.preset;
      const piper=data.voice==='piper';
      const options=piper && Array.isArray(sound.speakers)?sound.speakers:[];
      get('voice-speaker-label').hidden=options.length<2;
      speaker.replaceChildren(...options.map(v=>new Option(v.name,v.id)));
      const selected=options.find(v=>v.id===sound.speaker);
      if (selected) speaker.value=selected.id;
      get('voice-selected').textContent=sound.source==='unavailable'?'之前保存的声音缺失。请重新选择并保存。':
          '当前使用 '+(piper?(selected?.name || '超文'):'eSpeak NG')+' · '+
          labels[sound.preset]+'（'+sources[sound.source]+'）';
      get('voice-kind').textContent=piper?(options.length>1?'说话人和语速可分别选择。':'同一位说话人，三个预设只改变语速。'):
          '三个合成变体会改变音高和语速。只影响小特的动态回答。';
      if (sound.packError) get('voice-kind').textContent+=' 扩展音色包未通过校验，请检查清单与模型。';
    }
    get('voice-scope').textContent='只用内置样本，不录音、不操作盒子。'+
        (sound.localChat?'检查时会向配置的本地模型地址发送两句测试文字。请先确认该服务不会转发。':'外部服务跳过。');
    for (const stage of ['asr','ai','voice']) {
      const kind=stageKind(data,stage);
      const hint={asr:'未开启。启动时加 --asr vosk 即可安装。',ai:'未开启。对话模型需单独配置。',voice:'未开启。'};
      displayStage(stage,kind,kind==='off'?hint[stage]:kind==='local'?'尚未检查':'外部服务，本地自检跳过。');
    }
    controls();
    if (['asr','ai','voice'].every(stage=>stageKind(data,stage)!=='local')) check.disabled=true;
  }

  function api(path, signal, data) {
    const init={method:'POST',headers:{'X-BabyBox-Studio':'1'},signal,cache:'no-store'};
    if (data) {
      init.method='PUT';
      init.headers['Content-Type']='application/json';
      init.body=JSON.stringify(data);
    }
    return fetch('/api/voice/'+path,init);
  }

  function begin(probe=false) {
    cancel();
    job=new AbortController();
    job.probe=probe;
    controls();
    feedback.textContent='';
    feedback.dataset.state='';
    return job;
  }

  function end(token) {
    if (token===job) {
      job=null;
      controls();
    }
  }

  async function verify(stage,token) {
    displayStage(stage,'busy','正在检查…');
    const stop=new AbortController();
    token.signal.addEventListener('abort',()=>stop.abort(),{once:true});
    const timer=setTimeout(()=>stop.abort(),16000);
    try {
      const response=await api('check/'+stage,stop.signal);
      if (!response.ok) throw Error();
      const result=await response.json();
      if (token!==job) return;
      if (!['ok','error','off','skipped'].includes(result.state) ||
          !Number.isInteger(result.ms) || typeof result.message!=='string') throw Error();
      displayStage(stage,result.state,result.message+' · '+result.ms+' 毫秒');
    } catch {
      if (token===job) displayStage(stage,'error','检查未完成，请确认连接并稍后重试。');
    } finally {
      clearTimeout(timer);
    }
  }

  check.onclick=async ()=>{
    if (job?.probe) {
      cancel();
      for (const stage of ['asr','ai','voice']) {
        if (get('check-'+stage).dataset.state==='busy') displayStage(stage,'','已停止等待。');
      }
      controls();
      return;
    }
    const token=begin(true);
    for (const stage of ['asr','ai','voice']) {
      if (token!==job) return;
      if (stageKind(active,stage)==='local') await verify(stage,token);
    }
    end(token);
  };

  preview.onclick=async ()=>{
    const token=begin();
    const timer=setTimeout(()=>token.abort(),16000);
    feedback.textContent='正在本地合成…';
    try {
      const suffix=speaker.value?'/'+encodeURIComponent(speaker.value):'';
      const response=await api('preview/'+preset.value+'/'+phrase.value+suffix,token.signal);
      if (!response.ok || response.headers.get('Content-Type')!=='audio/wav') throw Error();
      const blob=await response.blob();
      if (token!==job) return;
      clipURL=URL.createObjectURL(blob);
      audio.src=clipURL;
      audio.hidden=false;
      feedback.textContent='只作试听，不会更改设置。';
      await audio.play().catch(()=>{
        if (token===job) feedback.textContent='音频已生成，请点播放。';
      });
    } catch {
      if (token!==job) return;
      feedback.dataset.state='error';
      feedback.textContent='未能试听。请点“检查本地服务”查看原因。';
    } finally {
      clearTimeout(timer);
      end(token);
    }
  };

  save.onclick=async ()=>{
    const token=begin();
    const timer=setTimeout(()=>token.abort(),16000);
    feedback.textContent='正在验证并保存…';
    try {
      const voices=speaker.value?{speaker:speaker.value,previousSpeaker:active.sound.speaker}:{};
      const response=await api('preset',token.signal,{preset:preset.value,previous:active.sound.preset,...voices});
      if (!response.ok) throw Error();
      const sound=await response.json();
      if (token!==job) return;
      if (sound.preset!==preset.value || sound.source!=='saved' ||
          (speaker.value && sound.speaker!==speaker.value)) throw Error();
      showSound({...active,sound});
      feedback.textContent='已生效。重启后会继续使用本次选择。';
    } catch {
      if (token!==job) return;
      feedback.dataset.state='error';
      feedback.textContent='未确认保存结果。请重新读取当前预设，再检查本地服务。';
    } finally {
      clearTimeout(timer);
      end(token);
    }
  };
  speaker.onchange=preset.onchange=phrase.onchange=()=>{stopAudio(); feedback.textContent=''; controls();};
  get('setup').addEventListener('close', cancel);
  get('setup').addEventListener('close', resetBackup);

  async function refresh() {
    // Revocation must remain available even when a voice setting breaks /api/setup.
    resetBackup();
    if (get('setup').open) requestBackup();
    cancel();
    get('voice-lab').hidden=true;
    current?.abort();
    const request = new AbortController();
    current=request;
    const timer=setTimeout(()=>request.abort(),6000);
    get('setup-retry').disabled=true;
    try {
      const response=await fetch('/api/setup',{cache:'no-store', signal:request.signal});
      if (!response.ok) throw Error();
      const data=await response.json();
      if (!validate(data)) throw Error();
      if (request===current) show(data);
    } catch {
      if (request!==current) return;
      mode.textContent='状态未知';
      delete mode.dataset.ready;
      get('providers').hidden=true;
      for (const name of ['pair','ai','asr','voice']) get(name+'-state').textContent='';
      get('privacy-mode').textContent='';
      get('pair-guide').textContent=instructions;
      get('setup-error').hidden=false;
      get('setup-error').textContent='暂时无法读取服务配置。请检查工作台版本和网络，再重新读取。';
    } finally {
      clearTimeout(timer);
      if (request===current) get('setup-retry').disabled=false;
    }
  }
  get('setup-open').onclick=()=>{
    get('setup').showModal();
    refresh();
  };
  get('setup-retry').onclick=refresh;
  get('refresh-button').addEventListener('click',refresh);
  refresh();
})();
