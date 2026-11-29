'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { classify, normalise } = require('../src/challenges');
const { ALLOWED } = require('../src/lcu');

let n = 0;
const t = (name, fn) => { fn(); n++; console.log('ok -', name); };
const modes = (o) => classify({ name: '', description: '', ...o }).sort();

t('ARAM via gameModes', () => assert.deepStrictEqual(modes({ gameModes: ['ARAM'] }), ['aram']));
t('Arena via CHERRY', () => assert.deepStrictEqual(modes({ gameModes: ['CHERRY'] }), ['arena']));
t('Ranked text → ranked + rift', () => assert.deepStrictEqual(modes({ gameModes: ['CLASSIC'], description: 'Win Ranked Solo/Duo games' }), ['ranked', 'rift']));
t('German ranked text', () => assert.ok(modes({ description: 'Gewinne Ranglistenspiele' }).includes('ranked')));
t('Co-op vs AI → bots, not rift', () => assert.deepStrictEqual(modes({ gameModes: ['CLASSIC'], description: 'Win Co-op vs. AI games' }), ['bots']));
t('German Koop gegen KI', () => assert.ok(modes({ description: 'Gewinne Koop-gegen-KI-Spiele'.replace(/-/g, ' ') }).includes('bots')));
t('"bot lane" is not a bot game', () => assert.ok(!modes({ gameModes: ['CLASSIC'], description: 'Kill the enemy bot lane' }).includes('bots')));
t('no modes → any', () => assert.deepStrictEqual(modes({ gameModes: [] }), ['any']));
t('multi-mode challenge', () => assert.deepStrictEqual(modes({ gameModes: ['CLASSIC', 'ARAM', 'CHERRY', 'URF'] }), ['aram', 'arena', 'rift', 'rotating']));

t('normalise progress', () => {
  const [c] = normalise({ 1: { id: 1, name: 'x', currentLevel: 'GOLD', currentValue: 75, currentThreshold: 50, nextLevel: 'PLATINUM', nextThreshold: 100, thresholds: { GOLD: { value: 50 }, PLATINUM: { value: 100 } } } });
  assert.strictEqual(c.pct, 0.75); assert.strictEqual(c.remaining, 25); assert.strictEqual(c.stepPct, 0.5); assert.ok(!c.maxed);
});
t('normalise reverse direction', () => {
  const [c] = normalise([{ id: 2, isReverseDirection: true, currentLevel: 'SILVER', currentValue: 5.5, nextLevel: 'GOLD', nextThreshold: 5, thresholds: { SILVER: { value: 6 }, GOLD: { value: 5 }, MASTER: { value: 2 } } }]);
  assert.ok(Math.abs(c.pct - 5 / 5.5) < 1e-9); assert.strictEqual(c.remaining, 0.5);
});
t('normalise maxed', () => {
  const [c] = normalise([{ id: 3, currentLevel: 'MASTER', currentValue: 200, nextLevel: '', thresholds: { IRON: { value: 1 }, MASTER: { value: 100 } } }]);
  assert.ok(c.maxed); assert.strictEqual(c.pct, null);
});
t('sample data loads', () => {
  const s = JSON.parse(fs.readFileSync(path.join(__dirname, 'sample.json'), 'utf8'));
  const list = normalise(s.challenges);
  assert.ok(list.length > 20);
  assert.ok(list.some(c => c.modes.includes('bots')) && list.some(c => c.modes.includes('arena')) && list.some(c => c.modes.includes('ranked')));
});
t('LCU allow-list is read-only and narrow', () => {
  assert.strictEqual(ALLOWED.length, 6);
  assert.ok(!ALLOWED.some(r => r.test('/lol-game-data/assets/v1/champion-icons/../x.png')));
  assert.ok(!ALLOWED.some(r => r.test('/lol-lobby/v2/lobby')));
  const src = fs.readFileSync(path.join(__dirname, '..', 'src', 'lcu.js'), 'utf8');
  assert.ok(!/method:\s*'(POST|PUT|PATCH|DELETE)'/.test(src));
  assert.ok(!/child_process|tasklist|wmic|Get-Process|ReadProcessMemory/i.test(src.replace(/\/\*[\s\S]*?\*\//, '')));
});
console.log(`\n${n} Tests bestanden`);
