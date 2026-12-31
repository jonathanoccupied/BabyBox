'use strict';

// This is a read-only summary. Never interpolate server values, endpoints or tokens.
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
    if (data.asr === 'doubao') notes.push('识别时会把语音发送给豆包。');
    if (data.voice === 'doubao') notes.push('朗读时会把文字发送给豆包。');
    if (data.ai !== 'off') notes.push('对话内容由配置的 '+ai[data.ai]+' 处理。');
    if (data.voice === 'off' && data.ai === 'off' && data.asr === 'off') notes.push('朗读、识别和 AI 对话均未开启。');
    else if (data.asr !== 'doubao' && ['piper','espeak'].includes(data.voice) && data.ai === 'off')
      notes.push('语音合成在本地运行，AI 对话已关闭。');
    return notes.join('');
  }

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
  }

  async function refresh() {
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
