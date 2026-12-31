'use strict';

function createJournal({$, make}) {
  const PAGE = 30;
  const filters = {
    all: () => true,
    help: row => row.lastHelped,
    due: row => row.ready,
    familiar: row => row.familiar && Array.from(row.term).length === 1,
    words: row => Array.from(row.term).length > 1,
  };
  const clock = new Intl.DateTimeFormat('zh-CN', {
    timeZone:'Asia/Shanghai', year:'numeric', month:'2-digit', day:'2-digit',
    hour:'2-digit', minute:'2-digit', hourCycle:'h23'
  });
  const date = seconds => clock.format(new Date(seconds*1000));
  let report, request, filter = 'all', limit = PAGE;

  function entry(row) {
    const item = make('article', '', 'practice-row');
    const column = (name, text, cls='') => {
      const part = make('div', '', cls);
      part.append(make('small',name,'column-name'), make('span',text));
      return part;
    };
    const word = make('div', '', 'practice-term');
    const context = make('div');
    context.append(make('strong',row.example), make('small',row.theme));
    word.append(make('b',row.term), context);
    const status = row.lastHelped ? '提示后认出' : '首答直接选中';
    const last = column('最近一次', status, row.lastHelped ? 'hinted' : 'recognized');
    const contextNote = [row.lastPreview && '看过范字', row.familiar && '已学会'].filter(Boolean);
    if (contextNote.length) last.append(make('small',contextNote.join(' · ')));
    item.append(word, last, column('首答 / 提示后', row.independent+' / '+row.helped),
      column('上次练习', date(row.last)), column('下次复习', date(row.due), row.ready ? 'ready' : ''));
    return item;
  }

  function list() {
    if (!report) return;
    const query = $('practice-search').value.trim();
    const rows = report.items.filter(row => filters[filter](row) &&
      [row.term,row.theme,row.example].some(value => value.includes(query)));
    for (const node of document.querySelectorAll('[data-study]')) {
      const active = node.dataset.study === filter;
      node.classList.toggle('active', active);
      node.setAttribute('aria-pressed', String(active));
    }
    $('practice-rows').replaceChildren(...rows.slice(0, limit).map(entry));
    $('practice-empty').hidden = rows.length > 0;
    $('practice-more').hidden = rows.length <= limit;
  }

  const number = value => value.toLocaleString('zh-CN');
  const groups = {
    mastered: {title:'已学会', size:12, empty:'初次认出后，两次到期复习都能不看范字独立认出，就算学会了。'},
    learning: {title:'学习中', size:12, empty:'还没有正在练习的字。'},
    new: {title:'未开始', size:24, empty:'这些字都练过了。'}
  };
  const selector = $('character-stage');
  const search = $('character-search');
  let offsets = {};

  function showCharacter({term, stage, row}, state) {
    $('character-name').textContent = term;
    const info = $('character-info');
    info.replaceChildren(make('p', stage+' · '+groups[state].title));
    if (row) {
      const lines = [
        ['例词', row.example],
        ['首答选中', row.independent+' 次'],
        ['提示后认出', row.helped+' 次'],
        ['上次练习', date(row.last)],
        ['下次复习', row.ready ? '待复习' : date(row.due)]
      ];
      const details = make('dl');
      for (const [key,value] of lines) details.append(make('dt',key),make('dd',value));
      info.append(details);
    } else {
      info.append(make('p','还没有这个字的练习记录。'));
    }
    $('character-detail').showModal();
  }

  function drawGroup(state, rows, filtered) {
    const {size, title, empty} = groups[state];
    const node = part => $(state+'-'+part);
    const max = Math.max(0, Math.floor((rows.length-1)/size)*size);
    const start = Math.min(offsets[state] || 0, max);
    const page = rows.slice(start, start+size);
    node('count').textContent = number(rows.length)+' 字';
    node('grid').replaceChildren(...page.map(item => {
      const button = make('button', item.term);
      button.type = 'button';
      button.setAttribute('aria-label', item.term+'，'+title+'，'+item.stage);
      button.onclick = () => showCharacter(item, state);
      return button;
    }));
    node('note').hidden = rows.length > 0;
    node('note').textContent = filtered ? '没有符合条件的字。' : empty;
    node('pager').hidden = rows.length <= size;
    node('range').textContent = '第 '+number(start+1)+'–'+number(start+page.length)+' 字';
    for (const [key,direction] of [['prev',-1],['next',1]]) {
      const target = start + direction * size;
      node(key).disabled = target < 0 || target > max;
      node(key).onclick = () => {
        offsets = {...offsets, [state]:target};
        drawGroup(state, rows, filtered);
      };
    }
  }

  function drawBoard() {
    if (!report?.paired) return;
    const query = new Set(search.value.trim());
    const practiced = new Map(report.items.map(row => [row.term, row]));
    const scoped = report.stages.filter(stage => !selector.value || stage.name === selector.value);
    const characters = scoped.flatMap(stage => Array.from(stage.characters, term => ({
      term, stage:stage.name, row:practiced.get(term)
    }))).filter(item => !query.size || query.has(item.term));
    $('character-empty').hidden = characters.length > 0;
    $('character-board').hidden = !characters.length;
    const scope = Boolean(query.size || selector.value);
    drawGroup('mastered', characters.filter(c => c.row?.familiar), scope);
    drawGroup('learning', characters.filter(c => c.row && !c.row.familiar), scope);
    drawGroup('new', characters.filter(c => !c.row), scope);
  }

  function setScope() {
    const previous = selector.value;
    const options = report.stages.map(s => new Option(s.name+' · '+number(s.total)+' 字',s.name));
    selector.replaceChildren(new Option('全部阶段 · '+number(report.counts.totalCharacters)+' 字',''), ...options);
    selector.value = options.some(o => o.value === previous) ? previous : '';
    drawBoard();
  }

  function resetPages() {
    offsets = {};
    drawBoard();
  }
  selector.onchange = resetPages;
  search.oninput = resetPages;
  $('character-reset').onclick = () => {
    selector.value = search.value = '';
    resetPages();
    search.focus();
  };

  function path(stages, current) {
    $('practice-stages').replaceChildren(...stages.map(stage => {
      const line = make('li');
      if (stage.name === current.name) line.setAttribute('aria-current', 'step');
      line.append(make('strong',stage.name), make('span',stage.sample.join('　')),
        make('small','练过 '+number(stage.seen)+' / '+number(stage.total)+' 字'));
      return line;
    }));
  }

  // Never render attempts, progress counts or the previous family's selection in a preview.
  function preview(stages) {
    if (!Array.isArray(stages) || !stages.length) return;
    $('course-list').replaceChildren(...stages.map(({name, characters}, index) => {
      if (typeof name !== 'string' || typeof characters !== 'string' ||
          !/^[一-鿿]{1,3000}$/u.test(characters)) throw Error();
      const stage = make('details');
      const summary = make('summary',name);
      summary.append(make('small',number(characters.length)+' 字'));
      stage.append(summary, make('p',characters));
      stage.open = index === 0;
      return stage;
    }));
    $('course-preview').hidden = false;
  }

  function draw() {
    const {counts, stage, stages, synced, paired, items, week} = report;
    if (paired !== true) {
      clear();
      $('practice-search').value = selector.value = search.value = '';
      offsets = {};
      if (paired === false) preview(stages);
      $('practice-message').textContent = '还没有配对设备，完成配对后就能同步练习记录。';
      return;
    }
    $('course-preview').hidden = true;
    $('course-list').replaceChildren();
    $('practice-message').textContent = items.length ? '上次同步 '+date(synced)+' · 北京时间' :
      '和孩子在盒子上完成第一轮识字游戏，联网后就能看到练习记录。';
    setScope();
    path(stages, stage);
    $('practice-data').hidden = false;
    $('practice-history').hidden = !items.length;
    if (!items.length) {
      for (const id of ['practice-rows','practice-breakdown','history-count']) $(id).replaceChildren();
      $('next-title').textContent = '第一轮会遇见';
      $('next-terms').replaceChildren(...stage.sample.map(term => make('b',term)));
      return;
    }
    $('history-count').textContent = number(counts.characters)+' 个字 · '+number(counts.words)+' 个词句';
    $('practice-breakdown').textContent = '近 7 天练习了 '+week.days+' 天，首答选中 '+week.independent+' 次，提示后认出 '+week.helped+' 次。按最近练习排序，时间均为北京时间。';
    const upcoming = [...items].sort((a,b) => a.due - b.due);
    $('next-title').textContent = counts.due ? '待复习 · '+counts.due+' 项' : '下次复习 · '+date(upcoming[0].due);
    const next = upcoming.filter(row => row.ready || row.due === upcoming[0].due);
    $('next-terms').replaceChildren(...next.slice(0,5).map(row => make('b',row.term)));
    if (next.length > 5) $('next-terms').append(make('span','还有 '+(next.length-5)+' 项'));
    list();
  }

  function clearDetail() {
    $('character-detail').close();
    $('character-info').replaceChildren();
    $('character-name').replaceChildren();
  }

  function clear() {
    report = undefined;
    $('course-preview').hidden = true;
    $('course-list').replaceChildren();
    $('practice-data').hidden = true;
    clearDetail();
    for (const state of Object.keys(groups)) {
      for (const key of ['grid','count','range','note']) $(state+'-'+key).replaceChildren();
      $(state+'-prev').onclick = $(state+'-next').onclick = null;
    }
    for (const id of ['practice-rows','next-terms','practice-stages','practice-breakdown','history-count','next-title']) {
      $(id).replaceChildren();
    }
  }

  function close() {
    request?.abort();
    request = undefined;
    clear();
    $('practice-search').value = '';
    selector.value = search.value = '';
    offsets = {};
    $('practice-history').open = false;
    filter = 'all';
    limit = PAGE;
  }

  async function refresh() {
    request?.abort();
    const current = new AbortController();
    request = current;
    const timer = setTimeout(()=>current.abort(), 10000);
    $('practice-message').textContent = '正在读取学习记录…';
    try {
      const response = await fetch('/api/learning', {cache:'no-store', signal:current.signal});
      if (!response.ok) throw Error();
      const next = await response.json();
      if (request !== current || current.signal.aborted) return;
      clearDetail();
      report = next;
      draw();
      $('status').textContent = '家庭工作台已连接';
    } catch {
      if (request !== current) return;
      clear();
      $('practice-message').textContent = '暂时无法读取学习记录，请检查连接后刷新。';
      $('status').textContent = '连接中断';
    } finally {
      clearTimeout(timer);
    }
  }

  for (const node of document.querySelectorAll('[data-study]')) {
    node.onclick = () => { filter = node.dataset.study; limit = PAGE; list(); };
  }
  $('practice-search').oninput = () => { limit = PAGE; list(); };
  $('practice-more').onclick = () => { limit += PAGE; list(); };
  return {close, refresh};
}
