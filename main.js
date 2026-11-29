'use strict';
const { app, BrowserWindow, ipcMain, dialog, session, Menu, shell, protocol } = require('electron');
const fs = require('fs');
const path = require('path');
const lcu = require('./src/lcu');
const { normalise, MODES } = require('./src/challenges');

if (process.env.CHALLENGEWERK_DATA) app.setPath('userData', path.resolve(process.env.CHALLENGEWERK_DATA));
const TEST_MODE = !!process.env.CHALLENGEWERK_SNAPSHOT;
const DEMO = !!process.env.CHALLENGEWERK_DEMO;
if (!TEST_MODE && !app.requestSingleInstanceLock()) app.quit();

app.commandLine.appendSwitch('disable-background-networking');
Menu.setApplicationMenu(null);

const SETTINGS_FILE = () => path.join(app.getPath('userData'), 'settings.json');
const DEFAULTS = { leagueDir: '', autoRefreshMin: 0, favorites: [], hideRetired: true, hideCapstones: true, maxLevel: '' };
let settings = { ...DEFAULTS };
function loadSettings() { try { settings = { ...DEFAULTS, ...JSON.parse(fs.readFileSync(SETTINGS_FILE(), 'utf8')) }; } catch {} }
function saveSettings() { fs.mkdirSync(app.getPath('userData'), { recursive: true }); fs.writeFileSync(SETTINGS_FILE(), JSON.stringify(settings, null, 2)); }

let win = null;
let lastGood = null; // last successful snapshot, kept while a game is running

// ---------- Champions (names + icons from the client's own asset store, cached on disk) ----------
const CHAMPS_FILE = () => path.join(app.getPath('userData'), 'champions.json');
const ICON_DIR = () => path.join(app.getPath('userData'), 'icons');
let champions = null; // [{id, name, alias}]

function loadChampionCache() {
  if (DEMO) { champions = JSON.parse(fs.readFileSync(path.join(__dirname, 'test', 'sample.json'), 'utf8')).champions; return; }
  try { champions = JSON.parse(fs.readFileSync(CHAMPS_FILE(), 'utf8')); } catch {}
}

async function refreshChampions(lock) {
  const raw = await lcu.get(lock, '/lol-game-data/assets/v1/champion-summary.json');
  // ids ≥ 10000 are mode variants (e.g. Swarm), -1 is "None"
  const list = (Array.isArray(raw) ? raw : []).filter(c => c.id > 0 && c.id < 10000).map(c => ({ id: c.id, name: c.name, alias: c.alias }));
  if (list.length) { champions = list; fs.mkdirSync(app.getPath('userData'), { recursive: true }); fs.writeFileSync(CHAMPS_FILE(), JSON.stringify(list)); }
}

const iconWaiters = new Map();
let iconActive = 0;
const iconQueue = [];
async function championIcon(id) {
  const file = path.join(ICON_DIR(), `${id}.png`);
  try { return fs.readFileSync(file); } catch {}
  if (DEMO) return null;
  if (iconWaiters.has(id)) return iconWaiters.get(id);
  const p = (async () => {
    const lock = lcu.readLockfile(settings.leagueDir);
    if (!lock || inGame) return null; // never query during a match
    while (iconActive >= 4) await new Promise(r => iconQueue.push(r)); // gentle on the client: max 4 at once
    iconActive++;
    let buf;
    try { buf = await lcu.get(lock, `/lol-game-data/assets/v1/champion-icons/${id}.png`, { raw: true }); }
    finally { iconActive--; iconQueue.shift()?.(); }
    fs.mkdirSync(ICON_DIR(), { recursive: true });
    fs.writeFileSync(file, buf);
    return buf;
  })().catch(() => null).finally(() => iconWaiters.delete(id));
  iconWaiters.set(id, p);
  return p;
}
let inGame = false;

async function load() {
  if (DEMO) {
    const raw = JSON.parse(fs.readFileSync(path.join(__dirname, 'test', 'sample.json'), 'utf8'));
    return { status: 'ok', demo: true, phase: 'Lobby', summoner: raw.summoner, summary: raw.summary, challenges: normalise(raw.challenges), fetchedAt: Date.now() };
  }
  const lock = lcu.readLockfile(settings.leagueDir);
  if (!lock) {
    const dir = lcu.installFound(settings.leagueDir);
    return { status: dir ? 'offline' : 'notfound', dir, cached: lastGood };
  }
  let phase = 'None';
  try { phase = await lcu.get(lock, '/lol-gameflow/v1/gameflow-phase'); } catch (e) {
    return { status: 'offline', dir: lock.dir, error: e.message, cached: lastGood };
  }
  // During a running match nothing else is requested – the client is left alone.
  inGame = phase === 'InProgress' || phase === 'Reconnect';
  if (inGame) return { status: 'ingame', phase, cached: lastGood };
  if (!champions || !lastGood) await refreshChampions(lock).catch(() => {});

  try {
    const [summoner, raw, summary] = await Promise.all([
      lcu.get(lock, '/lol-summoner/v1/current-summoner').catch(() => null),
      lcu.get(lock, '/lol-challenges/v1/challenges/local-player'),
      lcu.get(lock, '/lol-challenges/v1/summary-player-data/local-player').catch(() => null),
    ]);
    lastGood = {
      status: 'ok', phase,
      summoner: summoner && { gameName: summoner.gameName || summoner.displayName, tagLine: summoner.tagLine, level: summoner.summonerLevel },
      summary: summary && { level: summary.overallChallengeLevel, points: summary.totalChallengeScore, title: summary.title?.name },
      challenges: normalise(raw),
      fetchedAt: Date.now(),
    };
    return lastGood;
  } catch (e) {
    return { status: e.code === 'NOTREADY' ? 'loading' : 'offline', dir: lock.dir, error: e.message, cached: lastGood };
  }
}

function handle(name, fn) {
  ipcMain.handle(name, async (ev, ...args) => {
    if (!ev.senderFrame?.url?.startsWith('file://')) return { ok: false, error: 'Nicht erlaubt' };
    try { return { ok: true, value: await fn(...args) }; }
    catch (e) { return { ok: false, error: e.message || String(e) }; }
  });
}

handle('init', () => ({ settings, modes: MODES, demo: DEMO }));
handle('champions', () => champions || []);
handle('load', load);
handle('settings', patch => {
  const p = patch || {};
  if (typeof p.leagueDir === 'string') settings.leagueDir = p.leagueDir.slice(0, 500);
  if (Number.isFinite(p.autoRefreshMin)) settings.autoRefreshMin = Math.max(0, Math.min(60, Math.round(p.autoRefreshMin)));
  if (Array.isArray(p.favorites)) settings.favorites = p.favorites.filter(x => Number.isFinite(x)).slice(0, 2000);
  if (typeof p.maxLevel === 'string' && (p.maxLevel === '' || require('./src/challenges').LEVELS.includes(p.maxLevel))) settings.maxLevel = p.maxLevel;
  for (const k of ['hideRetired', 'hideCapstones']) if (typeof p[k] === 'boolean') settings[k] = p[k];
  saveSettings();
  return settings;
});
handle('pickDir', async () => {
  const r = await dialog.showOpenDialog(win, { title: 'League-of-Legends-Ordner wählen', properties: ['openDirectory'] });
  if (r.canceled || !r.filePaths[0]) return null;
  settings.leagueDir = r.filePaths[0];
  saveSettings();
  return settings.leagueDir;
});
handle('openRules', () => shell.openExternal('https://support.riotgames.com/en-us/riot/events/third-party-applications'));

function createWindow() {
  win = new BrowserWindow({
    width: 1280, height: 820, minWidth: 900, minHeight: 560,
    backgroundColor: '#0b0f17', title: 'Challengewerk',
    icon: path.join(__dirname, 'assets', 'icon.png'),
    show: !TEST_MODE,
    webPreferences: { preload: path.join(__dirname, 'preload.js'), contextIsolation: true, sandbox: true, nodeIntegration: false },
  });
  win.loadFile(path.join(__dirname, 'renderer', 'index.html'));
  win.webContents.setWindowOpenHandler(() => ({ action: 'deny' }));
  win.webContents.on('will-navigate', e => e.preventDefault());

  if (!TEST_MODE) return;
  const steps = (process.env.CHALLENGEWERK_STEPS || '').split(';;').map(s => s.trim()).filter(Boolean);
  win.webContents.once('did-finish-load', async () => {
    const wait = ms => new Promise(r => setTimeout(r, ms));
    await wait(1200);
    for (const s of steps) {
      const m = /^wait (\d+)$/.exec(s);
      if (m) { await wait(+m[1]); continue; }
      try { const r = await win.webContents.executeJavaScript(s); if (r !== undefined) console.log('STEP>', JSON.stringify(r)); }
      catch (e) { console.log('STEP-ERR>', e.message); }
      await wait(300);
    }
    const img = await win.webContents.capturePage();
    fs.writeFileSync(process.env.CHALLENGEWERK_SNAPSHOT, img.toPNG());
    console.log('SNAPSHOT>', process.env.CHALLENGEWERK_SNAPSHOT);
    app.quit();
  });
}

protocol.registerSchemesAsPrivileged([{ scheme: 'champ', privileges: { standard: true, secure: true } }]);

app.whenReady().then(() => {
  loadSettings();
  loadChampionCache();
  // champ://icon/<id> → champion icon from the local cache or the client's asset store
  protocol.handle('champ', async req => {
    const m = /^champ:\/\/icon\/(\d{1,5})$/.exec(req.url.replace(/\/$/, ''));
    const buf = m ? await championIcon(Number(m[1])) : null;
    return buf ? new Response(buf, { headers: { 'content-type': 'image/png', 'cache-control': 'max-age=86400' } }) : new Response(null, { status: 404 });
  });
  // The renderer may load nothing from the network; the main process only talks to 127.0.0.1.
  session.defaultSession.webRequest.onBeforeRequest((d, cb) => cb({ cancel: !/^(file|devtools|data|champ):/.test(d.url) }));
  createWindow();
});
app.on('second-instance', () => { if (win) { if (win.isMinimized()) win.restore(); win.focus(); } });
app.on('window-all-closed', () => app.quit());
