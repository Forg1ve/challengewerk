'use strict';
const $ = s => document.querySelector(s);
const esc = s => String(s ?? '').replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const fmt = n => Number(n).toLocaleString('de-DE', { maximumFractionDigits: 1 });

const LEVEL_DE = { NONE: 'Ohne', IRON: 'Eisen', BRONZE: 'Bronze', SILVER: 'Silber', GOLD: 'Gold', PLATINUM: 'Platin', DIAMOND: 'Diamant', MASTER: 'Meister', GRANDMASTER: 'Großmeister', CHALLENGER: 'Challenger' };
const LEVEL_SHORT = { NONE: '–', IRON: 'I', BRONZE: 'B', SILVER: 'S', GOLD: 'G', PLATINUM: 'P', DIAMOND: 'D', MASTER: 'M', GRANDMASTER: 'GM', CHALLENGER: 'C' };
const LEVELS = Object.keys(LEVEL_DE);
const CAT_DE = { IMAGINATION: 'Fantasie', EXPERTISE: 'Expertise', VETERANCY: 'Veteranenstatus', TEAMWORK: 'Teamwork', COLLECTION: 'Sammlung', LEGACY: 'Vermächtnis' };
const FILTERS = [
  { id: 'open', label: 'Noch offen' },
  { id: 'notstarted', label: 'Nicht begonnen' },
  { id: 'done', label: 'Maximiert' },
  { id: 'fav', label: '★' },
  { id: 'all', label: 'Alle' },
];
const color = l => `var(--${String(l || 'none').toLowerCase()})`;

const state = { champs: [], champById: new Map(), open: new Set(), champQ: {}, modes: [], mode: 'all', filter: 'open', category: '', sort: 'closest', q: '', data: null, settings: {}, timer: null };

// Rank cap: levels above the chosen target are ignored everywhere (list, counts, "Am nächsten dran").
// A challenge that already reached the target counts as finished.
function applyCap(c) {
  const cap = state.settings.maxLevel;
  if (!cap || c.maxed || !c.nextLevel) return c;
  const capIdx = LEVELS.indexOf(cap);
  if (LEVELS.indexOf(c.nextLevel) <= capIdx) return c;
  return { ...c, maxed: true, capReached: true, pct: null, stepPct: null, remaining: null, ladder: false };
}

function visibleBase() {
  const list = state.data?.challenges || [];
  return list.filter(c => !(state.settings.hideRetired && c.retired) && !(state.settings.hideCapstones && c.isCapstone)).map(applyCap);
}

function matchesFilter(c) {
  switch (state.filter) {
    case 'open': return !c.maxed;
    case 'notstarted': return c.currentLevel === 'NONE';
    case 'done': return c.maxed;
    case 'fav': return state.settings.favorites.includes(c.id);
    default: return true;
  }
}

function sorted(list) {
  const by = {
    closest: (a, b) => (b.pct ?? -1) - (a.pct ?? -1),
    step: (a, b) => (b.stepPct ?? -1) - (a.stepPct ?? -1),
    remaining: (a, b) => (a.remaining ?? Infinity) - (b.remaining ?? Infinity),
    level: (a, b) => LEVELS.indexOf(a.currentLevel) - LEVELS.indexOf(b.currentLevel) || (b.pct ?? -1) - (a.pct ?? -1),
    name: (a, b) => a.name.localeCompare(b.name, 'de'),
  }[state.sort];
  return [...list].sort((a, b) => by(a, b) || a.name.localeCompare(b.name, 'de'));
}

function renderModes() {
  const base = visibleBase();
  $('#modes').innerHTML = state.modes.map(m => {
    const inMode = m.id === 'all' ? base : base.filter(c => c.modes.includes(m.id));
    const open = inMode.filter(c => !c.maxed).length;
    return `<button data-mode="${m.id}" class="${m.id === state.mode ? 'active' : ''}" title="${inMode.length} gesamt, ${open} offen"><span>${esc(m.label)}</span><span class="n">${open}/${inMode.length}</span></button>`;
  }).join('');
}

function renderPlayer() {
  const d = state.data;
  if (!d?.summoner && !d?.summary) { $('#player').innerHTML = '<span class="muted">Kein Spieler geladen</span>'; return; }
  const s = d.summoner || {}, sum = d.summary || {};
  $('#player').innerHTML = `
    <div class="name">${esc(s.gameName || 'Unbekannt')}${s.tagLine ? `<span class="muted"> #${esc(s.tagLine)}</span>` : ''}</div>
    ${sum.level ? `<div style="color:${color(sum.level)}">${esc(LEVEL_DE[sum.level] || sum.level)}${sum.points != null ? ` · ${fmt(sum.points)} Punkte` : ''}</div>` : ''}
    ${sum.title ? `<div class="muted">Titel: ${esc(sum.title)}</div>` : ''}`;
}

function progressHtml(c) {
  if (c.capReached) return `<div class="prog"><div class="nums"><span>Ziel (${esc(LEVEL_DE[state.settings.maxLevel])}) erreicht</span><b>${fmt(c.current)}</b></div><div class="bar"><i style="width:100%;background:${color(c.currentLevel)}"></i></div><div class="rest">nächste Stufe ${esc(LEVEL_DE[c.nextLevel])} ausgeblendet</div></div>`;
  if (c.maxed) return `<div class="prog"><div class="nums"><span>Höchste Stufe erreicht</span><b>${fmt(c.current)}</b></div><div class="bar"><i style="width:100%;background:${color(c.currentLevel)}"></i></div></div>`;
  if (c.ladder) return `<div class="prog"><div class="nums"><span>Ranglisten-Stufe (${esc(LEVEL_DE[c.nextLevel])})</span><b>${fmt(c.current)}</b></div><div class="bar"><i style="width:100%;background:${color(c.currentLevel)};opacity:.5"></i></div><div class="rest">${c.position ? `Platz ${fmt(c.position)}` : 'Platzierungsbasiert'}${c.percentile != null ? ` · Top ${fmt(c.percentile * 100)} %` : ''}</div></div>`;
  const pct = Math.round((c.pct ?? 0) * 100);
  const steps = c.thresholds.filter(t => t.level !== 'GRANDMASTER' && t.level !== 'CHALLENGER');
  const curIdx = LEVELS.indexOf(c.currentLevel);
  const nextName = `<span style="color:${color(c.nextLevel)}">${esc(LEVEL_DE[c.nextLevel] || c.nextLevel)}</span>`;
  // tierNames: value is a rank tier (lower = better) – show names instead of numbers
  const tierOf = v => c.thresholds.find(t => t.value === v)?.level;
  const nums = c.tierNames
    ? `<span>Rang: <b>${esc(LEVEL_DE[tierOf(c.current)] || fmt(c.current))}</b> → ${esc(LEVEL_DE[tierOf(c.next)] || fmt(c.next))}</span>`
    : `<span><b>${fmt(c.current)}</b> / ${fmt(c.next)}</span>`;
  const rest = c.remaining === 0 ? `Ziel für ${nextName} erreicht – Aktualisierung durch Riot ausstehend`
    : c.tierNames ? `Noch ${fmt(c.remaining)} Rang-Stufe(n) bis ${nextName}`
    : `${c.reverse ? 'Senken um' : 'Noch'} <b style="color:var(--text)">${fmt(c.remaining)}</b> bis ${nextName}`;
  return `<div class="prog">
    <div class="nums">${nums}<span>${pct} %</span></div>
    <div class="bar"><i style="width:${pct}%;background:${color(c.nextLevel)}"></i></div>
    <div class="rest">${rest}</div>
    <div class="steps">${steps.map(t => `<span title="${esc(LEVEL_DE[t.level])}: ${fmt(t.value)}" style="${LEVELS.indexOf(t.level) <= curIdx ? `background:${color(t.level)}` : ''}"></span>`).join('')}</div>
  </div>`;
}

function cardHtml(c) {
  const modeLabels = c.modes.filter(m => m !== 'any').map(id => state.modes.find(m => m.id === id)?.label.split(' (')[0]).filter(Boolean);
  const fav = state.settings.favorites.includes(c.id);
  return `<article class="card" id="c-${c.id}">
    <div class="badge" style="background:${color(c.currentLevel)}" title="${esc(LEVEL_DE[c.currentLevel])}">${LEVEL_SHORT[c.currentLevel] || '?'}</div>
    <div>
      <div class="title">${esc(c.name)}</div>
      <div class="desc">${esc(c.description)}</div>
      <div class="tags">
        ${c.category ? `<span class="tag">${esc(CAT_DE[c.category] || c.category)}</span>` : ''}
        ${c.parentName ? `<span class="tag">${esc(c.parentName)}</span>` : ''}
        ${modeLabels.map(l => `<span class="tag mode">${esc(l)}</span>`).join('')}
        ${c.retired ? '<span class="tag">eingestellt</span>' : ''}
        ${c.listType === 'CHAMPION' ? champToggleHtml(c) : ''}
      </div>
    </div>
    ${progressHtml(c)}
    <button class="star ${fav ? 'on' : ''}" data-fav="${c.id}" title="Favorit">★</button>
    ${c.listType === 'CHAMPION' && state.open.has(c.id) ? champPanelHtml(c) : ''}
  </article>`;
}

// ---------- Champion lists ----------
function champSplit(c) {
  const byId = state.champById;
  const pool = c.availableIds.length ? c.availableIds : state.champs.map(x => x.id);
  const poolSet = new Set(pool);
  const done = new Set(c.completedIds.filter(id => !c.availableIds.length || poolSet.has(id)));
  const name = id => byId.get(id)?.name || `#${id}`;
  const sort = (a, b) => name(a).localeCompare(name(b), 'de');
  return {
    done: [...done].sort(sort),
    missing: pool.filter(id => !done.has(id)).sort(sort),
    name,
    noDetail: c.completedIds.length === 0 && c.current > 0, // client didn't send the per-champion list
  };
}

function champToggleHtml(c) {
  if (!state.champs.length && !c.availableIds.length) return '';
  const s = champSplit(c);
  return `<button class="champ-toggle ${state.open.has(c.id) ? 'open' : ''}" data-champs="${c.id}">
    <span class="ok">✓ ${s.done.length}</span> · <span class="miss">${s.missing.length} fehlen</span> ▾</button>`;
}

function champIcon(id, name, done) {
  return `<div class="champ ${done ? 'done' : ''}" title="${esc(name)}${done ? ' – erledigt' : ' – fehlt'}">
    <div class="pic"><img src="champ://icon/${id}" alt="" loading="lazy"><span class="ini">${esc(name.slice(0, 2))}</span>${done ? '<i>✓</i>' : ''}</div>
    <div class="cn">${esc(name)}</div></div>`;
}

function champPanelHtml(c) {
  const s = champSplit(c);
  const q = (state.champQ[c.id] || '').toLowerCase();
  const f = ids => q ? ids.filter(id => s.name(id).toLowerCase().includes(q)) : ids;
  const miss = f(s.missing), done = f(s.done);
  return `<div class="champ-panel" data-panel="${c.id}">
    <input class="champ-search" data-cq="${c.id}" placeholder="Champion suchen …" value="${esc(state.champQ[c.id] || '')}">
    ${s.noDetail ? '<div class="note">Der Client liefert für diese Challenge keine Liste der bereits gezählten Champions – unten stehen alle möglichen.</div>' : ''}
    <h4>Fehlen noch <span>${s.missing.length}</span></h4>
    <div class="champ-grid">${miss.map(id => champIcon(id, s.name(id), false)).join('') || '<div class="note">–</div>'}</div>
    <h4>Bereits abgehakt <span>${s.done.length}</span></h4>
    <div class="champ-grid">${done.map(id => champIcon(id, s.name(id), true)).join('') || '<div class="note">–</div>'}</div>
  </div>`;
}

function render() {
  renderModes();
  renderPlayer();
  const d = state.data;
  if (!d?.challenges) { $('#closest').innerHTML = ''; $('#count').textContent = ''; return; }

  let inMode = visibleBase().filter(c => state.mode === 'all' || c.modes.includes(state.mode));
  if (state.category) inMode = inMode.filter(c => c.category === state.category);

  // "Am nächsten dran" – top 6 of the mode, independent of the list filter
  const near = inMode.filter(c => c.pct != null && c.pct < 1).sort((a, b) => b.pct - a.pct).slice(0, 6);
  $('#closest').innerHTML = near.length ? `<h3>Am nächsten dran – ${esc(state.modes.find(m => m.id === state.mode)?.label)}</h3>` + near.map(c => `
    <div class="mini" data-jump="${c.id}">
      <div class="t" title="${esc(c.name)}">${esc(c.name)}</div>
      <div class="s">noch ${fmt(c.remaining)} bis <span style="color:${color(c.nextLevel)}">${esc(LEVEL_DE[c.nextLevel])}</span></div>
      <div class="big">${Math.round(c.pct * 100)} %</div>
      <div class="bar"><i style="width:${Math.round(c.pct * 100)}%;background:${color(c.nextLevel)}"></i></div>
    </div>`).join('') : '';

  const q = state.q.trim().toLowerCase();
  let list = inMode.filter(matchesFilter);
  if (q) list = list.filter(c => (c.name + ' ' + c.description + ' ' + c.parentName).toLowerCase().includes(q));
  list = sorted(list);
  $('#count').textContent = `${list.length} von ${inMode.length} Challenges`;
  const shown = list.slice(0, 400);
  $('#list').innerHTML = shown.length ? shown.map(cardHtml).join('') + (list.length > shown.length ? `<div class="count">… ${list.length - shown.length} weitere – Suche oder Filter verwenden</div>` : '')
    : '<div class="empty">Keine Challenges für diese Auswahl.</div>';
}

function setStatus(html) { $('#status').innerHTML = html; }

function showEmpty(title, text) {
  $('#closest').innerHTML = '';
  $('#count').textContent = '';
  $('#list').innerHTML = `<div class="empty"><h2>${title}</h2><p>${text}</p></div>`;
}

async function refresh() {
  $('#refresh').disabled = true;
  try {
    const r = await window.api.load();
    const time = d => new Date(d).toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' });
    if (r.status === 'ok') {
      state.data = r;
      if (!state.champs.length) {
        state.champs = await window.api.champions().catch(() => []);
        state.champById = new Map(state.champs.map(x => [x.id, x]));
      }
      setStatus(`<span class="dot ok"></span><b>${r.demo ? 'Demo-Daten' : 'Verbunden'}</b> · ${r.challenges.length} Challenges · Stand ${time(r.fetchedAt)}`);
      buildCategories();
      render();
      return;
    }
    if (r.cached) { state.data = r.cached; render(); }
    const stand = r.cached ? ` · zeige Stand ${time(r.cached.fetchedAt)}` : '';
    if (r.status === 'ingame') setStatus(`<span class="dot warn"></span><b>Match läuft</b> – Abfragen pausiert, bis das Spiel vorbei ist${stand}`);
    else if (r.status === 'loading') setStatus(`<span class="dot warn"></span><b>Client lädt noch</b> – gleich erneut versuchen${stand}`);
    else if (r.status === 'notfound') setStatus('<span class="dot err"></span><b>League nicht gefunden</b> – Ordner in den Einstellungen wählen');
    else setStatus(`<span class="dot err"></span><b>Client nicht gestartet</b>${stand}`);
    if (!r.cached) showEmpty(r.status === 'notfound' ? 'League of Legends nicht gefunden' : 'League-Client starten',
      r.status === 'notfound' ? 'Wähle in den Einstellungen (⚙) den Installationsordner, z. B. <code>C:\\Riot Games\\League of Legends</code>.'
        : r.status === 'ingame' ? 'Während eines Matches werden keine Daten abgefragt. Nach dem Spiel auf „Aktualisieren“ klicken.'
        : 'Starte den League-Client und melde dich an, dann auf „Aktualisieren“ klicken.');
  } catch (e) {
    setStatus(`<span class="dot err"></span>${esc(e.message)}`);
  } finally { $('#refresh').disabled = false; }
}

function buildCategories() {
  const cats = [...new Set((state.data?.challenges || []).map(c => c.category).filter(Boolean))].sort();
  $('#category').innerHTML = '<option value="">Alle Kategorien</option>' + cats.map(c => `<option value="${esc(c)}" ${c === state.category ? 'selected' : ''}>${esc(CAT_DE[c] || c)}</option>`).join('');
}

function setupAuto() {
  clearInterval(state.timer);
  const m = state.settings.autoRefreshMin;
  if (m > 0) state.timer = setInterval(refresh, m * 60000);
}

async function saveSettings(patch) { state.settings = await window.api.settings(patch); }

async function init() {
  const { settings, modes } = await window.api.init();
  state.settings = settings;
  state.modes = modes;
  $('#filters').innerHTML = FILTERS.map(f => `<button data-filter="${f.id}" class="${f.id === state.filter ? 'active' : ''}">${f.label}</button>`).join('');

  $('#modes').addEventListener('click', e => { const b = e.target.closest('[data-mode]'); if (b) { state.mode = b.dataset.mode; render(); } });
  $('#filters').addEventListener('click', e => {
    const b = e.target.closest('[data-filter]'); if (!b) return;
    state.filter = b.dataset.filter;
    document.querySelectorAll('#filters button').forEach(x => x.classList.toggle('active', x === b));
    render();
  });
  $('#search').addEventListener('input', e => { state.q = e.target.value; render(); });
  $('#sort').addEventListener('change', e => { state.sort = e.target.value; render(); });
  $('#category').addEventListener('change', e => { state.category = e.target.value; render(); });
  $('#cap').value = state.settings.maxLevel || '';
  $('#cap').addEventListener('change', async e => { await saveSettings({ maxLevel: e.target.value }); render(); });
  $('#refresh').addEventListener('click', refresh);
  // Broken icon (not cached, client offline) → show initials instead
  document.addEventListener('error', e => { if (e.target.tagName === 'IMG') e.target.classList.add('broken'); }, true);
  $('#list').addEventListener('input', e => {
    const inp = e.target.closest('[data-cq]'); if (!inp) return;
    const id = Number(inp.dataset.cq);
    state.champQ[id] = inp.value;
    const card = document.getElementById('c-' + id);
    const c = visibleBase().find(x => x.id === id);
    if (!card || !c) return;
    card.querySelector('.champ-panel').outerHTML = champPanelHtml(c);
    const ni = card.querySelector('[data-cq]'); ni.focus(); ni.setSelectionRange(ni.value.length, ni.value.length);
  });
  $('#list').addEventListener('click', async e => {
    const t = e.target.closest('[data-champs]');
    if (t) {
      const id = Number(t.dataset.champs);
      state.open.has(id) ? state.open.delete(id) : state.open.add(id);
      const c = visibleBase().find(x => x.id === id);
      const card = document.getElementById('c-' + id);
      if (c && card) card.outerHTML = cardHtml(c);
      return;
    }
    const b = e.target.closest('[data-fav]'); if (!b) return;
    const id = Number(b.dataset.fav);
    const favs = new Set(state.settings.favorites);
    favs.has(id) ? favs.delete(id) : favs.add(id);
    await saveSettings({ favorites: [...favs] });
    render();
  });
  $('#closest').addEventListener('click', e => {
    const m = e.target.closest('[data-jump]'); if (!m) return;
    let el = document.getElementById('c-' + m.dataset.jump);
    if (!el) { state.filter = 'all'; state.q = ''; $('#search').value = ''; document.querySelectorAll('#filters button').forEach(x => x.classList.toggle('active', x.dataset.filter === 'all')); render(); el = document.getElementById('c-' + m.dataset.jump); }
    el?.scrollIntoView({ behavior: 'smooth', block: 'center' });
    el?.classList.remove('flash'); void el?.offsetWidth; el?.classList.add('flash');
  });

  // Settings dialog
  const dlg = $('#settings');
  $('#openSettings').addEventListener('click', () => {
    $('#dir').value = state.settings.leagueDir || '';
    $('#auto').value = String(state.settings.autoRefreshMin);
    $('#hideRetired').checked = state.settings.hideRetired;
    $('#hideCapstones').checked = state.settings.hideCapstones;
    dlg.showModal();
  });
  $('#pick').addEventListener('click', async () => { const d = await window.api.pickDir(); if (d) $('#dir').value = d; });
  $('#rules').addEventListener('click', e => { e.preventDefault(); window.api.openRules(); });
  $('#closeSettings').addEventListener('click', async () => {
    await saveSettings({ leagueDir: $('#dir').value.trim(), autoRefreshMin: Number($('#auto').value), hideRetired: $('#hideRetired').checked, hideCapstones: $('#hideCapstones').checked });
    dlg.close();
    setupAuto();
    refresh();
  });

  setupAuto();
  render();
  refresh();
}

init();
