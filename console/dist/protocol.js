"use strict";

const sonariaProtocol = (() => {
  // Console protocol v1. Leave unrecognised lines available in the raw log.
  const fields = line => Object.fromEntries(Array.from(line.matchAll(/(?:^| )([a-z_]+)=([^ ]+)/g), m => [m[1], m[2]]));
  const numeric = (value, min = 0) => value !== undefined && Number.isFinite(Number(value)) && Number(value) >= min;
  const count = value => numeric(value) && Number.isSafeInteger(Number(value));
  const ratio = (correct, wrong) => correct + wrong ? 100 * correct / (correct + wrong) : null;

  function decode(line, sampleRate) {
    const f = fields(line);
    if (line.startsWith('STATUS ') && f.v === '1' && ['live','practice','demo'].includes(f.mode)
        && ['active','stopped','ready','complete'].includes(f.state) && f.song
        && [f.correct,f.wrong,f.total,f.detected,f.sweep_total,f.sweep_errors,f.run].every(count)
        && numeric(f.sample_rate, 1)) {
      return {kind:'status', mode:f.mode, state:f.state, song:f.song, correct:+f.correct, wrong:+f.wrong,
        total:+f.total, detected:+f.detected, sweepTotal:+f.sweep_total, sweepErrors:+f.sweep_errors,
        direction:f.direction, run:+f.run, debug:f.debug === '1', telemetry:f.telemetry === '1', sampleRate:+f.sample_rate};
    }
    const score = /^SCORE ([\w-]+) (.+) notes=(\d+) bpm=(\d+)$/.exec(line);
    if (score) return {kind:'score', id:score[1], title:score[2]};
    if (line.startsWith('EVENT ') && ['correct','wrong'].includes(f.result)
        && [f.index,f.correct,f.wrong,f.sample,f.onset].every(count) && f.expected && f.actual) {
      const latency = sampleRate > 0 && +f.onset > 0 && +f.sample >= +f.onset ? (+f.sample - +f.onset) * 1000 / sampleRate : null;
      return {kind:'event', song:f.song, index:+f.index, expected:f.expected, actual:f.actual, result:f.result,
        correct:+f.correct, wrong:+f.wrong, accuracy:ratio(+f.correct,+f.wrong), complete:f.complete === '1',
        sample:+f.sample, onset:+f.onset, latency};
    }
    if (line.startsWith('FRAME ') && count(f.sample) && numeric(f.hz) && numeric(f.compute_us) && numeric(f.dbfs,-Infinity) && f.note) {
      return {kind:'frame', sample:+f.sample, actual:f.note, hz:+f.hz, dbfs:+f.dbfs, compute:+f.compute_us / 1000};
    }
    const sweep = /^DEMO RESULT direction=(\w+) detected=(\d+)\/(\d+) errors=(\d+) accuracy=([\d.]+)% rate=([\d.]+) notes\/s$/.exec(line);
    if (sweep && +sweep[3] > 0 && numeric(sweep[5]) && numeric(sweep[6])) {
      return {kind:'sweep', direction:sweep[1], detected:+sweep[2], sweepTotal:+sweep[3],
        sweepErrors:+sweep[4], accuracy:+sweep[5], rate:+sweep[6]};
    }
    if (/^(TRACE |BLOCK |DEBUG )/.test(line)) return {kind:'debug'};
    if (line.startsWith('ERROR')) return {kind:'error'};
    return {kind:'message'};
  }

  function accuracyFor(s) {
    if (s?.mode === 'practice') return ratio(s.correct,s.wrong);
    if (s?.mode === 'demo' && s.state === 'complete' && s.sweepTotal) return 100 * (1 - s.sweepErrors / s.sweepTotal);
    return null;
  }

  // CR, LF and CRLF may be split across arbitrary USB read boundaries.
  function lineReceiver(onLine) {
    const decoder = new TextDecoder();
    let partial = '', overflow = false;
    return bytes => {
      for (const piece of decoder.decode(bytes, {stream:true}).split(/([\r\n])/)) {
        if (piece === '\r' || piece === '\n') {
          if (partial && !overflow) onLine(partial.replace(/\x1b\[[0-9;]*m/g,''));
          partial = '';
          overflow = false;
        } else if (!overflow) {
          partial += piece;
          overflow = partial.length > 4096;
        }
      }
    };
  }

  return {accuracyFor, decode, lineReceiver};
})();
