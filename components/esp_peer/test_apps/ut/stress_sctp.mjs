// SPDX-License-Identifier: CC0-1.0
// Drive both data channels continuously. Only telemetry crosses Puppeteer's
// protocol, not payloads. The browser clock determines the offered-load period.
import { setTimeout as delay } from 'node:timers/promises';

export function stressConfig() {
  const seconds = Number(process.env.STRESS_SECONDS || 7200);
  const size = Number(process.env.STRESS_SIZE || 1152);
  // Keep both directions busy without a large Chrome flight overrunning
  // the S3's UDP receive mailbox while the S3 is also transmitting.
  const tx = Number(process.env.SCTP_SEND_CACHE || 20480);
  const rx = Number(process.env.SCTP_RECV_CACHE || 16384);
  const high = Number(process.env.STRESS_BUFFER || 8192);
  if (!Number.isInteger(seconds) || seconds < 10 || seconds > 86400 || seconds % 10 ||
      !Number.isInteger(size) || size < 16 || size > 1172 ||
      ![tx, rx, high].every(n => Number.isInteger(n) && n >= 1200 && n <= 262144)) {
    throw new Error('Invalid STRESS_SECONDS (multiple of 10), STRESS_SIZE, STRESS_BUFFER or SCTP cache');
  }
  return { seconds, size, tx, rx, high };
}

// Executed in Chrome. Each endpoint numbers each channel independently.
function begin({ size, seconds, high }) {
  const u = window.__ut;
  const [a, b] = u.dcs;
  if (!a.ordered || a.maxRetransmits !== null || a.maxPacketLifeTime !== null ||
      b.ordered || b.maxRetransmits !== 0 || a.id === b.id) throw new Error('wrong channel setup');
  const rx = [0, 1].map(() => ({ count: 0, next: 0, duplicate: 0, reordered: 0, corrupt: 0 }));
  const seen = new Uint8Array(4096);
  const tx = [0, 0];
  let board, lastStatus, failure, start, stopped = false;
  const outbound = new Uint8Array(size);
  const view = new DataView(outbound.buffer);
  const fill = () => {
    if (stopped || failure || !start || performance.now() >= start + seconds * 1000) return;
    try {
      // Keep a bounded high-water mark on each queue. Do not let one
      // blocked channel consume the other's application queue.
      for (let k = 0; k < 2; k++) {
        const dc = u.dcs[k];
        for (let n = 0; n < Math.ceil(high / size) && dc.bufferedAmount < high; n++) {
          const seq = tx[k];
          const byte = seq ^ (seq >>> 8) ^ (seq >>> 16) ^ (seq >>> 24) ^ (0x30 + k);
          view.setUint32(0, seq, true);
          for (let i = 4; i < size; i++) outbound[i] = byte + i;
          dc.send(outbound);
          tx[k]++;
        }
      }
    } catch (err) {
      failure = String(err);
    }
  };
  for (const dc of u.dcs) {
    dc.bufferedAmountLowThreshold = Math.floor(high / 2);
    dc.onbufferedamountlow = fill;
    dc.onerror = e => { failure = `channel ${dc.label}: ${e.error?.message || 'error'}`; };
    dc.onclose = () => { failure = `closed ${dc.label}`; };
  }
  u.onBench = (k, bytes) => {
    const r = rx[k];
    if (bytes.length !== size) { r.corrupt++; return; }
    const seq = new DataView(bytes.buffer).getUint32(0, true);
    const byte = seq ^ (seq >>> 8) ^ (seq >>> 16) ^ (seq >>> 24) ^ (0x90 + k);
    for (let i = 4; i < size; i++) {
      if (bytes[i] !== ((byte + i) & 255)) { r.corrupt++; return; }
    }
    if (seq < r.next) {
      if (!k || r.next - seq > seen.length || seen[seq % seen.length]) { r.duplicate++; return; }
      r.reordered++;
    } else {
      if (k) {
        for (let j = Math.max(r.next, seq - seen.length + 1); j <= seq; j++) seen[j % seen.length] = 0;
      } else if (seq !== r.next) r.reordered++;
      r.next = seq + 1;
    }
    if (k) seen[seq % seen.length] = 1;
    r.count++;
  };
  u.onStress = text => {
    const v = text.slice(7).split(',').map(Number);
    if (v.length !== 19 || !v.every(Number.isSafeInteger)) { failure = 'bad board report'; return; }
    const channel = i => ({ count: v[i], next: v[i+1], duplicate: v[i+2], reordered: v[i+3], corrupt: v[i+4] });
    board = { stopped: !!v[0], poll: v[1], uptimeMs: v[2], tx: v.slice(3,5), rx: [channel(5),channel(10)],
      internalFree: v[15], psramFree: v[16], rssi: v[17], blocked: v[18] };
    lastStatus = performance.now();
    if (!start) {
      start = lastStatus;
      fill();
    }
  };
  const timer = setInterval(fill, 10); // fallback if no low-water event is delivered
  u.snapshot = () => {
    const now = performance.now();
    if (failure) throw new Error(failure);
    if (!board) return null;
    return { elapsedMs: Math.round(now - start), statusAgeMs: Math.round(now - lastStatus),
      connection: u.pc.connectionState, buffered: u.dcs.map(dc => dc.bufferedAmount), board, tx, rx };
  };
  u.stopStress = () => {
    stopped = true;
    clearInterval(timer);
    a.send('stress:stop');
  };
  a.send('stress:start');
}

function describe(s, prev, cfg, final) {
  const dt = final ? cfg.seconds : (s.elapsedMs - (prev?.elapsedMs || 0)) / 1000;
  const boardDt = prev ? (s.board.uptimeMs - prev.board.uptimeMs) / 1000 : dt;
  const status = [];
  if (s.connection !== 'connected') status.push(s.connection);
  if (s.statusAgeMs > 4000) status.push('stale-board');
  function flow(sender, receiver, old, interval, tag) {
    return receiver.map((r, k) => {
      const sent = sender[k], added = r.count - (old?.[k].count || 0);
      const name = `${tag}-${k ? 'unreliable' : 'reliable'}`;
      // Board counters are sampled individually during traffic. Reconcile the
      // sequence high-water mark with the count only after the final drain.
      if (r.corrupt || r.duplicate || (!k && (r.reordered || (final && r.next !== r.count)))) {
        status.push(`${name}:integrity`);
      }
      if (!final && (!added || interval <= 0)) status.push(`${name}:no-progress`);
      if (final && (!sent || !r.count || r.count > sent || r.next > sent || (!k && r.count !== sent))) {
        status.push(`${name}:incomplete`);
      }
      const gaps = r.next - r.count;
      return { sent, received: r.count, bytes: r.count * cfg.size, gaps,
        ...(final ? { missing: sent - r.count } : {
          gapChange: gaps - (old ? old[k].next - old[k].count : 0),
        }),
        duplicate: r.duplicate, reordered: r.reordered, corrupt: r.corrupt,
        KiBps: +(interval > 0 ? added * cfg.size / 1024 / interval : 0).toFixed(2) };
    });
  }
  const toChrome = flow(s.board.tx, s.rx, prev?.rx, dt, 's3');
  const toS3 = flow(s.tx, s.board.rx, prev?.board.rx, boardDt, 'chrome');
  return { elapsedMs: s.elapsedMs, statusAgeMs: s.statusAgeMs, connection: s.connection, buffered: s.buffered,
    boardUptimeMs: s.board.uptimeMs, internalFree: s.board.internalFree, psramFree: s.board.psramFree, rssi: s.board.rssi,
    blocked: s.board.blocked, toChrome, toS3, status: status.length ? status.join(',') : 'ok' };
}

// The reliable telemetry can keep arriving while the opposite direction
// crawls along on retransmission timers. Watch each receiver separately.
export function progressWatchdog() {
  const peak = [0, 0, 0, 0], slow = [0, 0, 0, 0];
  const names = ['s3-reliable', 's3-unreliable', 'chrome-reliable', 'chrome-unreliable'];
  return row => {
    if (row.status !== 'ok') return row.status;
    const stalled = [];
    [...row.toChrome, ...row.toS3].forEach(({ KiBps }, i) => {
      peak[i] = Math.max(peak[i], KiBps);
      slow[i] = KiBps < peak[i] * 0.05 ? slow[i] + 1 : 0;
      if (!KiBps || slow[i] >= 2) stalled.push(`${names[i]}:stalled`);
    });
    return stalled.join(',');
  };
}

export async function runStress(page, cfg, emit) {
  await page.evaluate(begin, cfg);
  const sample = () => page.evaluate(() => window.__ut.snapshot());
  async function waitUntil(predicate, timeout, reason) {
    const end = performance.now() + timeout;
    while (performance.now() < end) {
      const s = await sample();
      if (s && predicate(s)) return s;
      await delay(50);
    }
    throw new Error(reason);
  }
  const initial = await waitUntil(() => true, 15000, 'no stress start report');
  const t0 = performance.now() - initial.elapsedMs;
  emit({ type: 'stress_start', ...cfg, channels: ['ordered reliable', 'unordered maxRetransmits=0'],
    browser: await page.browser().version(), initial: initial.board });
  let prev = { elapsedMs: 0, board: initial.board };
  const watchdog = progressWatchdog();
  for (let i = 1; i <= cfg.seconds / 10; i++) {
    await delay(Math.max(0, t0 + i * 10000 - performance.now()));
    let s = await sample();
    if (s.elapsedMs < i * 10000) {
      await delay(i * 10000 - s.elapsedMs + 1);
      s = await sample();
    }
    const row = describe(s, prev, cfg, false);
    const failure = watchdog(row) || (s.elapsedMs > i * 10000 + 10000 ? 'missed-sample' : '');
    if (failure) row.status = failure;
    emit({ type: 'stress_sample', index: i, ...row });
    if (failure) {
      await page.evaluate(() => window.__ut.stopStress()).catch(() => {});
      throw new Error(`stress failed at sample ${i}: ${failure}`);
    }
    prev = s;
  }
  await page.evaluate(() => window.__ut.stopStress());
  await waitUntil(s => s.board.stopped && s.buffered.every(v => !v), 30000, 'drain timeout');
  // Ordered STOP follows all reliable DATA; allow late unordered traffic
  // to arrive, then demand a fresh board snapshot on the reliable channel.
  await delay(2000);
  await page.evaluate(() => window.__ut.dc.send('stress:poll'));
  const s = await waitUntil(s => s.board.poll > 0, 15000, 'missing final status');
  const final = describe(s, null, cfg, true);
  const missing = final.toChrome[1].missing + final.toS3[1].missing;
  return { type: 'stress_final', ...final, missingUnreliable: missing,
    durationSeconds: cfg.seconds, drainMs: s.elapsedMs - prev.elapsedMs,
    allDelivered: !missing && final.status === 'ok',
    ok: final.status === 'ok' && prev.elapsedMs >= cfg.seconds * 1000 };
}
