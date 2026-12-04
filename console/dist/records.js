"use strict";

const sonariaRecords = (() => {
  let db;
  const memorySessions = new Map();
  const unsaved = new Map();
  const result = request => new Promise((resolve,reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });

  async function openRecords() {
    const request = indexedDB.open('sonaria-console',1);
    request.onupgradeneeded = () => {
      const store = request.result;
      store.createObjectStore('sessions',{keyPath:'id'});
      store.createObjectStore('rows',{keyPath:['session','seq']});
    };
    db = await result(request);
    db.onversionchange = () => { db.close(); db = null; };
  }

  function write(store, values) {
    return new Promise((resolve,reject) => {
      if (!db) { reject(new Error('无法使用本机存储')); return; }
      const tx = db.transaction(store,'readwrite');
      tx.oncomplete = resolve;
      tx.onabort = () => reject(tx.error || new Error('写入中断'));
      for (const v of values) tx.objectStore(store).put(v);
    });
  }

  function saveSession(s) {
    memorySessions.set(s.id,{...s});
    return write('sessions',[s]);
  }

  async function saveRows(rows) {
    if (!rows.length) return;
    try { await write('rows',rows); }
    catch (error) {
      const id = rows[0].session;
      if (!unsaved.has(id)) unsaved.set(id,[]);
      for (const row of rows) unsaved.get(id).push(row);
      throw error;
    }
  }

  async function listSessions() {
    const all = db ? await result(db.transaction('sessions').objectStore('sessions').getAll()) : [];
    const merged = new Map(all.map(s => [s.id,s]));
    for (const [id,s] of memorySessions) merged.set(id,s);
    return [...merged.values()].sort((a,b) => b.started-a.started);
  }

  const columns = {
    timestamp:'time', direction_io:'io', run_id:'run', mode:'mode', state:'state', type:'kind', song:'song', note_index:'index',
    expected:'expected', actual:'actual', result:'result', correct:'correct', wrong:'wrong', accuracy_pct:'accuracy',
    sample_index:'sample', onset_sample:'onset', sample_rate_hz:'sampleRate', onset_to_judgment_ms:'latency', frame_compute_ms:'compute',
    frequency_hz:'hz', level_dbfs:'dbfs', sweep_detected:'detected', sweep_total:'sweepTotal',
    sweep_errors:'sweepErrors', notes_per_second:'rate', raw_line:'raw'
  };
  function cell(v) {
    if (v === null || v === undefined) return '';
    let s = String(v);
    if (typeof v === 'string' && /^[=+@\-\t\r]/.test(s)) s = "'" + s;
    return '"' + s.replaceAll('"','""') + '"';
  }

  async function exportSession(s) {
    const rows = db ? await result(db.transaction('rows').objectStore('rows').getAll(
      IDBKeyRange.bound([s.id,0],[s.id,Number.MAX_SAFE_INTEGER]))) : [];
    for (const row of unsaved.get(s.id) || []) rows.push(row);
    rows.sort((a,b) => a.seq-b.seq);
    const lines = [Object.keys(columns).join(',')];
    for (const row of rows) lines.push(Object.values(columns).map(k => cell(row[k])).join(','));
    const url = URL.createObjectURL(new Blob(['\uFEFF',lines.join('\r\n'),'\r\n'],{type:'text/csv;charset=utf-8'}));
    const a = document.createElement('a');
    a.href = url;
    a.download = 'sonaria-' + new Date(s.started).toISOString().replace(/[:.]/g,'-') + '.csv';
    a.click();
    setTimeout(() => URL.revokeObjectURL(url),30000);
  }

  return {exportSession, listSessions, openRecords, saveRows, saveSession};
})();
