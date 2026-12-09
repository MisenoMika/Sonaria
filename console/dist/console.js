"use strict";

(() => {
  const {accuracyFor, decode, lineReceiver} = sonariaProtocol;
  const {exportSession, listSessions, openRecords, saveRows, saveSession} = sonariaRecords;

  const $ = id => document.getElementById(id);
  const stateNames = {ready:'就绪',active:'运行中',stopped:'已停止',complete:'已完成'};
  const modeNames = {practice:'跟谱练习',live:'实时音高',demo:'扫音演示'};
  let link = null, opening = false, device = null, frame = null, latencySum = 0, latencyCount = 0;
  let points = [], scores = new Map(), logs = [], frozen = false, renderPending = false;
  let storageMessage = '', noticeMessage = '';
  const writes = new Set();
  const themeKey = 'sonaria.console.theme';
  let plotGrid, plotTrace;

  function applyTheme(value) {
    const selector = $('theme');
    selector.value = value;
    if (!selector.value) selector.value = 'classic';
    document.documentElement.dataset.theme = selector.value;
    const palette = getComputedStyle(document.documentElement);
    plotGrid = palette.getPropertyValue('--plot-grid').trim();
    plotTrace = palette.getPropertyValue('--plot-trace').trim();
    document.querySelector('meta[name="theme-color"]').content = palette.getPropertyValue('--paper').trim();
  }

  let savedTheme;
  try { savedTheme = localStorage.getItem(themeKey); } catch { /* Storage is optional. */ }
  applyTheme(savedTheme);
  $('theme').onchange = event => {
    applyTheme(event.target.value);
    draw(performance.now());
    try { localStorage.setItem(themeKey, $('theme').value); } catch { /* Keep the selection for this visit. */ }
  };

  function notice(message) {
    noticeMessage = message;
    $('notice').textContent = [noticeMessage,storageMessage].filter(Boolean).join(' ');
    $('notice').hidden = !$('notice').textContent;
  }
  function storageIssue() {
    storageMessage = '本机存储不可用，部分记录仅保留在当前标签页。请在关闭前导出 CSV。';
    notice(noticeMessage);
  }
  const storageReady = openRecords().catch(storageIssue);
  function trackWrite(promise) {
    const done = promise.catch(storageIssue);
    writes.add(done);
    done.finally(() => writes.delete(done));
  }

  function clearMeasurements() {
    frame = null;
    points = [];
    latencySum = 0;
    latencyCount = 0;
  }
  function requestRender() {
    if (!renderPending) {
      renderPending = true;
      requestAnimationFrame(() => { renderPending = false; render(); });
    }
  }

  function logRow(io, raw, data) {
    const row = {session:link.session.id, seq:++link.seq, time:new Date().toISOString(), io,
      mode:device?.mode, run:device?.run, ...data, raw};
    logs.push(row);
    if (logs.length > 600) logs.shift();
    link.batch.push(row);
    requestRender();
  }
  function persist(c) {
    if (c.batch.length) trackWrite(saveRows(c.batch.splice(0)));
  }
  function updateSummary() {
    if (!device) return;
    const summary = device.mode === 'practice' ? [
      device.song, device.correct+' 正确 / '+(device.correct+device.wrong)+' 次判定',
      latencyCount ? '平均判定延迟 '+(latencySum/latencyCount).toFixed(1)+' ms' : ''
    ] : [modeNames[device.mode], device.mode === 'demo' && device.state === 'complete'
      ? '扫音准确率 '+accuracyFor(device).toFixed(1)+'%' : ''];
    link.session.summary = summary.filter(Boolean).join(' · ');
    trackWrite(saveSession(link.session));
  }
  function accept(line) {
    const data = decode(line,device?.sampleRate);
    if (data.kind === 'status') {
      if (!device || data.run !== device.run || data.mode !== device.mode) clearMeasurements();
      device = data;
      data.accuracy = accuracyFor(device);
      notice(data.telemetry ? '' : '设备回传已暂停。点击「同步状态」恢复采集。');
    } else if (data.kind === 'score') {
      scores.set(data.id,data.title);
    } else if (data.kind === 'frame' && device) {
      frame = data;
      points.push({t:performance.now(),level:data.dbfs});
    } else if (data.kind === 'event' && device?.mode === 'practice') {
      device.correct = data.correct;
      device.wrong = data.wrong;
      if (data.complete) device.state = 'complete';
      if (data.latency !== null) { latencyCount++; latencySum += data.latency; }
    } else if (data.kind === 'sweep' && device?.mode === 'demo') {
      Object.assign(device,{detected:data.detected,sweepTotal:data.sweepTotal,sweepErrors:data.sweepErrors,state:'complete'});
    } else if (data.kind === 'error' && !line.startsWith('ERROR song=')) {
      notice(device ? '设备返回错误：' + line.slice(6) : '设备尚未确认控制台协议，请检查 practice 固件版本并同步状态。');
    }
    logRow('RX',line,data);
    if (['event','status','sweep'].includes(data.kind)) updateSummary();
  }

  const encoder = new TextEncoder();
  function sendLines(c, lines) {
    if (!c || c.closing) return Promise.resolve();
    // Serialise button clicks, handshake retries and manual commands in wire order.
    c.outgoing = c.outgoing.then(async () => {
      for (const line of lines) {
        if (link !== c || c.closing) return;
        logRow('TX',line,{kind:'command'});
        persist(c);
        await c.writer.write(encoder.encode(line+'\n'));
      }
    }).catch(error => {
      if (link !== c || c.closing) return;
      stopLink(c,'串口写入失败：'+error.message);
    });
    return c.outgoing;
  }
  function sync(c) { return sendLines(c,['telemetry on','list']); }

  function stopLink(c, message = '') {
    if (c.closing) return;
    c.closing = true;
    c.endMessage = message;
    requestRender();
    c.reader.cancel().catch(() => {});
  }
  async function readLink(c) {
    const receive = lineReceiver(accept);
    try {
      while (!c.closing) {
        const {value,done} = await c.reader.read();
        if (done) break;
        receive(value);
        persist(c);
      }
    } catch (error) {
      if (!c.closing) c.endMessage = '串口连接中断：'+error.message;
    } finally {
      if (!c.closing && !c.endMessage) c.endMessage = '设备连接已结束。';
      c.closing = true;
      for (const timer of c.timers) clearTimeout(timer);
      c.reader.releaseLock();
      if (c.endMessage) await c.writer.abort().catch(() => {});
      await c.outgoing;
      c.writer.releaseLock();
      try { await c.port.close(); } catch { /* The port may already be unplugged. */ }
      persist(c);
      c.session.ended = Date.now();
      c.session.lines = c.seq;
      trackWrite(saveSession(c.session));
      link = null;
      notice(c.endMessage);
      render();
      if (!$('history').hidden) showHistory();
    }
  }

  async function toggleConnection() {
    if (opening || link?.closing || link?.disconnecting) return;
    if (link) {
      const c = link;
      c.disconnecting = true;
      render();
      // Release the telemetry subscription on an orderly disconnect.
      if (device?.telemetry) await sendLines(c,['telemetry off']);
      stopLink(c);
      return;
    }
    if (!navigator.serial || !window.isSecureContext) {
      notice('请用桌面 Chrome 或 Edge 打开本地 index.html，或访问 localhost 或 HTTPS 版控制台。'); return;
    }
    opening = true;
    notice('请在浏览器的串口列表中选择开发板的 USB-to-UART 接口。');
    render();
    let port, writer, reader, opened = false;
    try {
      port = await navigator.serial.requestPort();
      await port.open({baudRate:115200,dataBits:8,stopBits:1,parity:'none',flowControl:'none'});
      opened = true;
      await storageReady;
      writer = port.writable.getWriter();
      reader = port.readable.getReader();
      const session = {id:crypto.randomUUID(),started:Date.now()};
      link = {port,writer,reader,session,seq:0,batch:[],timers:[],outgoing:Promise.resolve(),closing:false,endMessage:''};
      trackWrite(saveSession(session));
      scores = new Map();
      logs = [];
      frozen = false;
      device = null;
      clearMeasurements();
      notice('串口已打开，正在同步设备状态和曲目。');
      const c = link;
      readLink(c);
      sync(c);
      for (const delay of [1100,2500]) c.timers.push(setTimeout(() => {
        if (link === c && !device) sync(c);
      },delay));
      c.timers.push(setTimeout(() => {
        if (link === c && !device) notice('尚未收到协议 v1 状态。请确认使用 USB-to-UART 接口及新版 practice 固件，然后点击「同步状态」。');
      },4200));
    } catch (error) {
      reader?.releaseLock();
      writer?.releaseLock();
      if (opened) await port.close().catch(() => {});
      notice(error.name === 'NotFoundError' ? '已取消选择串口。' : '连接失败，请关闭占用串口的监视器后重试。'+error.message);
    } finally { opening = false; render(); }
  }

  function command(line) {
    if (!line || !link || link.closing || link.disconnecting) return;
    if (!/^[\x20-\x7e]{1,79}$/.test(line)) { notice('请输入 1 至 79 个 ASCII 字符，每次发送一条指令。'); return; }
    const lines = [line];
    if (device && !device.telemetry && /^(mode |start$|stop$|restart$|select |debug )/.test(line)) lines.push('status');
    sendLines(link,lines);
  }
  function draw(now) {
    const canvas = $('signal');
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (!w || !h) return;
    const dpr = window.devicePixelRatio || 1;
    if (canvas.width !== Math.round(w*dpr) || canvas.height !== Math.round(h*dpr)) {
      canvas.width = Math.round(w*dpr); canvas.height = Math.round(h*dpr);
    }
    const ctx = canvas.getContext('2d');
    ctx.setTransform(dpr,0,0,dpr,0,0);
    ctx.clearRect(0,0,w,h);
    ctx.strokeStyle = plotGrid; ctx.lineWidth = 1; ctx.beginPath();
    for (let i=0;i<=10;i++) { const x=.5+i*(w-1)/10; ctx.moveTo(x,0); ctx.lineTo(x,h); }
    for (let i=0;i<=3;i++) { const y=.5+i*(h-1)/3; ctx.moveTo(0,y); ctx.lineTo(w,y); }
    ctx.stroke();
    while (points.length && points[0].t < now-10000) points.shift();
    $('plot-empty').hidden = points.length > 0;
    ctx.strokeStyle = plotTrace; ctx.lineWidth = 2; ctx.beginPath();
    let previous = -Infinity;
    for (const point of points) {
      const x = w*(1-(now-point.t)/10000);
      const y = 1+(h-2)*Math.min(1,Math.max(0,-point.level/90));
      if (point.t-previous > 500) ctx.moveTo(x-1,y);
      ctx.lineTo(x,y);
      previous = point.t;
    }
    ctx.stroke();
  }

  function renderLog() {
    if (frozen) return;
    const element = $('terminal'), filter = $('filter').value;
    const rows = logs.filter(r => filter === 'all' || (filter === 'event' ? r.kind === 'event' :
      !['frame','debug'].includes(r.kind))).slice(-100);
    // Frames often arrive while the activity filter is showing an unchanged tail.
    const key = [link?.session.id,filter,rows[0]?.seq,rows.at(-1)?.seq].join('/');
    if (element.dataset.key === key) return;
    element.dataset.key = key;
    const fragment = document.createDocumentFragment();
    for (const row of rows) {
      const div = document.createElement('div');
      div.className = 'log-entry '+(row.io === 'TX'?'tx':row.kind);
      const time = document.createElement('time'), direction = document.createElement('b'), line = document.createElement('span');
      time.textContent = new Date(row.time).toLocaleTimeString('zh-CN',{hour12:false});
      time.dateTime = row.time; direction.textContent = row.io; line.textContent = row.raw;
      div.append(time,direction,line); fragment.append(div);
    }
    if (!rows.length) {
      const empty = document.createElement('p');
      empty.className = 'log-empty';
      empty.textContent = link ? '等待匹配的串口消息…' : '连接设备后，指令和回传将显示在这里。';
      fragment.append(empty);
    }
    element.replaceChildren(fragment);
    element.scrollTop = element.scrollHeight;
  }

  function render() {
    const disconnecting = link?.closing || link?.disconnecting;
    const connected = Boolean(link && !disconnecting);
    const ready = connected && device;
    const practice = device?.mode === 'practice', demo = device?.mode === 'demo';
    const active = device?.state === 'active';
    const avail = navigator.serial && window.isSecureContext;
    $('connect-text').textContent = opening?'连接中…':disconnecting?'断开中…':link?'断开连接':'连接设备';
    $('connect').disabled = opening || Boolean(disconnecting);
    const status = $('connection-state');
    status.classList.toggle('online',connected);
    status.lastChild.textContent = connected ? '串口已连接' : '未连接';
    $('monitor-state').textContent = !connected?(frame?'最后读数':'等待设备'):!device?'同步中':!device.telemetry?'回传暂停':active?'采集中':'待机';
    $('mode').disabled = !ready;
    const direction = device?.direction?.toLowerCase();
    $('mode').value = demo && ['up','down'].includes(direction) ? 'demo '+direction : device?.mode || '';
    const select = $('score');
    if (scores.size && (select.options.length !== scores.size || select.options[0].value !== scores.keys().next().value)) {
      select.replaceChildren(...Array.from(scores,([id,title]) => new Option(title,id)));
    } else if (!scores.size && select.options[0]?.value !== '') select.replaceChildren(new Option('等待曲目列表',''));
    select.value = scores.has(device?.song) ? device.song : '';
    select.disabled = !ready || !practice || active || !scores.size;
    $('run-state').textContent = device ? (modeNames[device.mode]+' · '+stateNames[device.state]) : '—';
    $('start').disabled = !ready || !(practice || demo) || active;
    $('stop').disabled = !ready || !(practice || demo) || !active;
    $('restart').disabled = !ready || !(practice || demo);
    $('sync').disabled = !connected;
    $('debug').disabled = !ready;
    $('debug').textContent = device?.debug ? '关闭调试' : '开启调试';
    $('command').disabled = $('send').disabled = !connected;
    $('pitch').textContent = frame && frame.actual !== '--' ? frame.actual : '—';
    $('frequency').textContent = frame && frame.actual !== '--' ? frame.hz.toFixed(1) : '—';
    $('level').textContent = frame ? frame.dbfs.toFixed(1) : '—';
    $('compute').textContent = frame ? frame.compute.toFixed(2) : '—';
    const accuracy = accuracyFor(device);
    $('accuracy').textContent = accuracy == null ? '—' : accuracy.toFixed(1);
    $('accuracy-label').textContent = demo?'扫音准确率':'跟谱准确率';
    $('accuracy-detail').textContent = practice ? device.correct+' 正确 / '+(device.correct+device.wrong)+' 次判定'
      : demo ? (device.state==='complete'?device.sweepErrors+' 处编辑错误 / '+device.sweepTotal+' 键':'扫音结束后结算')
      : device ? '实时音高模式无参考曲谱' : '正确次数 / 总判定次数';
    $('latency').textContent = latencyCount ? (latencySum/latencyCount).toFixed(1) : '—';
    $('latency-detail').textContent = latencyCount ? '本轮 '+latencyCount+' 次有效起音' : '起音检测至音符判定';
    $('pause-log').textContent = frozen?'恢复滚动':'暂停滚动';
    $('pause-log').setAttribute('aria-pressed',String(frozen));
    if (!avail && !noticeMessage) notice('请用桌面 Chrome 或 Edge 打开本地 index.html，或访问 localhost 或 HTTPS 版控制台。');
    renderLog();
    draw(performance.now());
  }

  async function showHistory() {
    await storageReady;
    try {
      const sessions = await listSessions();
      $('history-count').textContent = sessions.length+' 次连接';
      const children = sessions.map(s => {
        const section = document.createElement('div'), info = document.createElement('div');
        section.className = 'session';
        const date = document.createElement('strong'), meta = document.createElement('p'), button = document.createElement('button');
        date.textContent = new Date(s.started).toLocaleString('zh-CN',{hour12:false});
        meta.textContent = link?.session.id === s.id ? '采集中' : s.ended ? '已结束 · '+s.lines+' 行串口记录' : '会话中断或在其他标签页采集';
        if (s.summary) meta.textContent += ' ｜ 最近一轮：'+s.summary;
        button.textContent = '导出 CSV';
        button.onclick = async () => {
          button.disabled = true;
          try { if (link) persist(link); await Promise.all([...writes]); await exportSession(s); }
          catch (error) { meta.textContent = '导出失败：'+error.message; }
          finally { button.disabled = false; }
        };
        info.append(date,meta); section.append(info,button); return section;
      });
      if (!children.length) {
        const empty = document.createElement('p'); empty.className='empty-history';
        empty.textContent='还没有采集记录。连接设备后会自动创建第一条记录。'; children.push(empty);
      }
      $('sessions').replaceChildren(...children);
    } catch (error) { $('sessions').textContent = '读取记录失败：'+error.message; }
  }
  function navigate() {
    const history = location.hash === '#history';
    $('workspace').hidden = history; $('history').hidden = !history;
    $('work-tab').toggleAttribute('aria-current',!history); $('history-tab').toggleAttribute('aria-current',history);
    $(history?'history-tab':'work-tab').setAttribute('aria-current','page');
    if (history) showHistory(); else render();
  }
  $('connect').onclick = toggleConnection;
  $('mode').onchange = e => command('mode '+e.target.value);
  $('score').onchange = e => command('select '+e.target.value);
  for (const button of document.querySelectorAll('[data-command]')) button.onclick = () => command(button.dataset.command);
  $('sync').onclick = () => sync(link);
  $('debug').onclick = () => command(device?.debug?'debug off':'debug on');
  $('pause-log').onclick = () => { frozen = !frozen; render(); };
  $('filter').onchange = () => { frozen = false; render(); };
  $('command-form').onsubmit = e => { e.preventDefault(); command($('command').value.trim()); $('command').value=''; };
  window.addEventListener('hashchange',navigate);
  new ResizeObserver(() => draw(performance.now())).observe($('signal'));
  setInterval(() => { if (points.length && !$('workspace').hidden) draw(performance.now()); },250);
  navigate();
})();
