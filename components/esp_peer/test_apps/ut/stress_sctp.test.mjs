// SPDX-License-Identifier: CC0-1.0
import assert from 'node:assert/strict';
import test from 'node:test';
import { progressWatchdog } from './stress_sctp.mjs';

const flow = KiBps => ({ KiBps });
const sample = (a, b, c, d) => ({
  status: 'ok', toChrome: [flow(a), flow(b)], toS3: [flow(c), flow(d)],
});

test('S3 keeps transmitting while both Chrome senders fall to a trickle', () => {
  // Reproduce the measured 39-minute failure without a board or wall-clock waits.
  const check = progressWatchdog();
  assert.equal(check(sample(344.29, 344.4, 273.35, 258.28)), '');
  assert.equal(check(sample(477.34, 477.23, 159.62, 152.32)), '');
  assert.equal(check(sample(675, 674.89, 2.7, 1.69)), '');
  assert.equal(check(sample(670.74, 670.86, 0.79, 0.34)),
    'chrome-reliable:stalled,chrome-unreliable:stalled');
});

test('any one idle channel fails even if its sibling and telemetry are healthy', () => {
  const names = ['s3-reliable', 's3-unreliable', 'chrome-reliable', 'chrome-unreliable'];
  names.forEach((name, i) => {
    const rates = [300, 300, 300, 300];
    rates[i] = 0;
    assert.equal(progressWatchdog()(sample(...rates)), `${name}:stalled`);
  });
});

test('isolated dips recover independently; integrity errors fail immediately', () => {
  const check = progressWatchdog();
  for (const speed of [200, 1, 200, 1]) {
    assert.equal(check(sample(300, 300, speed, 200)), '');
  }
  assert.equal(check({ status: 's3-reliable:integrity' }), 's3-reliable:integrity');
});
