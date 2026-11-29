'use strict';
/* Normalises raw LCU challenge objects and assigns them to game-mode categories. */

const LEVELS = ['NONE', 'IRON', 'BRONZE', 'SILVER', 'GOLD', 'PLATINUM', 'DIAMOND', 'MASTER', 'GRANDMASTER', 'CHALLENGER'];
const LADDER = new Set(['GRANDMASTER', 'CHALLENGER']); // rank-based, no fixed value

// Keyword matching works for English and German client languages.
const has = (txt, re) => re.test(txt);
const RX = {
  arena: /\barena\b/i,
  aram: /\baram\b|heulende[nr]? abgrund|howling abyss/i,
  ranked: /\branked\b|rangliste|gewertet|solo\/duo|\bflex\b/i,
  bots: /co-?op\s*(vs\.?|gegen)\s*(ai|ki)|koop\s*gegen\s*ki|\bbots\b|\bbot games?\b|bot-?spiele|\bai games?\b|gegen ki/i,
  swiftplay: /swiftplay|schnellspiel/i,
  rift: /summoner'?s rift|kluft der beschwörer|\brift\b|\bkluft\b/i,
  rotating: /\burf\b|ultimate spellbook|ultimatives zauberbuch|nexus blitz|nexus-blitz|one for all|einer für alle|swarm|schwarm/i,
};

const MODES = [
  { id: 'all', label: 'Alle' },
  { id: 'ranked', label: 'Ranked Solo/Duo & Flex' },
  { id: 'rift', label: "Summoner's Rift (Normal & Ranked)" },
  { id: 'swiftplay', label: 'Swiftplay' },
  { id: 'aram', label: 'ARAM' },
  { id: 'arena', label: 'Arena' },
  { id: 'bots', label: 'Bot Games (Koop vs. KI)' },
  { id: 'rotating', label: 'Rotierende Modi' },
  { id: 'any', label: 'Modusunabhängig / Sammlung' },
];

function classify(c) {
  const gm = (c.gameModes || []).map(s => String(s).toUpperCase());
  const txt = `${c.name} ${c.description} ${c.descriptionShort} ${c.parentName || ''} ${c.capstoneGroupName || ''}`;
  const set = new Set();

  if (gm.includes('CHERRY') || has(txt, RX.arena)) set.add('arena');
  if (gm.some(m => m === 'ARAM' || m.startsWith('KIWI')) || has(txt, RX.aram)) set.add('aram');
  if (gm.includes('SWIFTPLAY') || has(txt, RX.swiftplay)) set.add('swiftplay');
  if (has(txt, RX.bots)) set.add('bots');
  if (has(txt, RX.ranked)) set.add('ranked');
  if (['URF', 'ULTBOOK', 'NEXUSBLITZ', 'ONEFORALL', 'STRAWBERRY', 'BRAWL'].some(m => gm.includes(m)) || has(txt, RX.rotating)) set.add('rotating');

  const rift = gm.includes('CLASSIC') || has(txt, RX.rift);
  if (rift && !set.has('ranked') && !set.has('bots')) set.add('rift');
  if (set.has('ranked')) set.add('rift');           // ranked games are Summoner's Rift games

  // No mode restriction at all (gameModes empty or covers everything) → mode-independent
  if (set.size === 0) set.add('any');
  return [...set];
}

function levelIndex(l) { const i = LEVELS.indexOf(String(l || 'NONE').toUpperCase()); return i < 0 ? 0 : i; }

function normalise(raw, now = Date.now()) {
  const list = Array.isArray(raw) ? raw : Object.values(raw || {});
  const out = [];
  for (const c of list) {
    if (!c || typeof c !== 'object' || c.id == null) continue;
    const thresholds = Object.entries(c.thresholds || {})
      .map(([lvl, t]) => ({ level: lvl.toUpperCase(), value: Number(t?.value ?? t) || 0 }))
      .sort((a, b) => levelIndex(a.level) - levelIndex(b.level));
    const reverse = !!c.isReverseDirection;
    const current = Number(c.currentValue) || 0;
    const nextLevel = String(c.nextLevel || '').toUpperCase();
    // The thresholds table is authoritative; nextThreshold is sometimes stale (e.g. reverse challenges)
    const fromTable = thresholds.find(t => t.level === nextLevel);
    const next = fromTable ? fromTable.value : Number(c.nextThreshold) || 0;
    const tierNames = c.valueMapping === 'tierNames';
    const prev = Number(c.currentThreshold) || 0;
    const curLevel = String(c.currentLevel || 'NONE').toUpperCase();
    const top = thresholds.length ? thresholds[thresholds.length - 1].level : 'MASTER';
    const maxed = levelIndex(curLevel) >= levelIndex(top) || (!nextLevel && levelIndex(curLevel) > 0);
    const ladder = LADDER.has(nextLevel);

    let pct = null, remaining = null;
    if (!maxed && !ladder && next > 0) {
      if (reverse) pct = current > 0 ? Math.min(1, next / current) : 0;
      else pct = Math.max(0, Math.min(1, current / next));
      remaining = reverse ? Math.max(0, current - next) : Math.max(0, next - current);
    }
    // Progress within the current step (from last threshold to next)
    let stepPct = null;
    if (pct != null && !reverse && next > prev) stepPct = Math.max(0, Math.min(1, (current - prev) / (next - prev)));

    const retired = Number(c.retireTimestamp) > 0 && Number(c.retireTimestamp) < now;
    out.push({
      id: c.id,
      name: c.name || `#${c.id}`,
      description: c.description || c.descriptionShort || '',
      category: String(c.category || '').toUpperCase(),
      parentName: c.parentName || '',
      isCapstone: !!c.isCapstone,
      gameModes: c.gameModes || [],
      modes: classify(c),
      currentLevel: curLevel,
      nextLevel: maxed ? null : nextLevel || null,
      current, next, prev, reverse, maxed, tierNames, ladder, pct, stepPct, remaining, retired,
      percentile: c.percentile != null ? Number(c.percentile) : null,
      position: c.position || null,
      points: Number(c.pointsAwarded) || 0,
      thresholds,
      listType: c.idListType && c.idListType !== 'NONE' ? c.idListType : null,
      completedIds: (c.completedIds || []).filter(Number.isFinite),
      availableIds: (c.availableIds || []).filter(Number.isFinite),
    });
  }
  return out;
}

module.exports = { MODES, LEVELS, classify, normalise, levelIndex };
