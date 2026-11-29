'use strict';
/*
 * Read-only access to the League Client (LCU) – the client's own local HTTP API.
 *
 * Vanguard-safety by design:
 *  - Never opens, scans or inspects any process (no process list, no command line, no memory).
 *  - The ONLY input is the "lockfile" the League client itself writes into its install folder.
 *  - The ONLY network target is 127.0.0.1 on the port from that lockfile.
 *  - Only GET requests against an allow-list of read-only endpoints. No POST/PUT/DELETE,
 *    no WebSocket, no actions in the client, no automation.
 *  - The game itself ("League of Legends.exe") is never touched. While a match is running
 *    the app does not query anything except the gameflow phase.
 */
const fs = require('fs');
const path = require('path');
const https = require('https');

const DEFAULT_DIRS = ['C:/Riot Games/League of Legends', 'D:/Riot Games/League of Legends', 'E:/Riot Games/League of Legends'];
const INSTALLS_JSON = path.join(process.env.ProgramData || 'C:/ProgramData', 'Riot Games', 'RiotClientInstalls.json');

const ALLOWED = [
  /^\/lol-gameflow\/v1\/gameflow-phase$/,
  /^\/lol-summoner\/v1\/current-summoner$/,
  /^\/lol-challenges\/v1\/challenges\/local-player$/,
  /^\/lol-challenges\/v1\/summary-player-data\/local-player$/,
  /^\/lol-game-data\/assets\/v1\/champion-summary\.json$/,       // champion names
  /^\/lol-game-data\/assets\/v1\/champion-icons\/\d{1,5}\.png$/,  // champion icons (client assets)
];

class LcuError extends Error { constructor(code, msg) { super(msg); this.code = code; } }

/** Candidate install folders: user setting → Riot's own installs file → common defaults. */
function candidateDirs(customDir) {
  const out = [];
  if (customDir) out.push(customDir);
  try {
    const j = JSON.parse(fs.readFileSync(INSTALLS_JSON, 'utf8'));
    for (const p of Object.keys(j.associated_client || {})) {
      if (/League of Legends\/?$/i.test(p) && !/PBE/i.test(p)) out.push(p);
    }
  } catch {}
  out.push(...DEFAULT_DIRS);
  return [...new Set(out.map(p => path.normalize(p)))];
}

/** lockfile format: name:pid:port:password:protocol */
function readLockfile(customDir) {
  for (const dir of candidateDirs(customDir)) {
    const f = path.join(dir, 'lockfile');
    let txt;
    try { txt = fs.readFileSync(f, 'utf8'); } catch { continue; }
    const parts = txt.trim().split(':');
    if (parts.length < 5) continue;
    const port = Number(parts[2]);
    if (!Number.isInteger(port) || port < 1 || port > 65535) continue;
    return { dir, port, password: parts[3], protocol: parts[4] };
  }
  return null;
}

function installFound(customDir) {
  return candidateDirs(customDir).find(d => fs.existsSync(path.join(d, 'LeagueClient.exe'))) || null;
}

// The LCU uses a self-signed certificate; this agent is only ever used for 127.0.0.1.
const agent = new https.Agent({ rejectUnauthorized: false, keepAlive: false });

function get(lock, endpoint, { raw = false } = {}) {
  if (!ALLOWED.some(r => r.test(endpoint))) return Promise.reject(new LcuError('DENIED', 'Endpoint nicht freigegeben'));
  return new Promise((resolve, reject) => {
    const req = https.request({
      host: '127.0.0.1', port: lock.port, path: endpoint, method: 'GET', agent,
      headers: { Authorization: 'Basic ' + Buffer.from('riot:' + lock.password).toString('base64'), Accept: raw ? '*/*' : 'application/json' },
      timeout: 8000,
    }, res => {
      const chunks = []; let size = 0;
      res.on('data', c => { chunks.push(c); size += c.length; if (size > 50e6) req.destroy(); });
      res.on('end', () => {
        if (res.statusCode === 404) return reject(new LcuError(raw ? 'NOTFOUND' : 'NOTREADY', raw ? 'Datei nicht gefunden' : 'Client noch nicht bereit (404)'));
        if (res.statusCode < 200 || res.statusCode >= 300) return reject(new LcuError('HTTP', 'LCU antwortet mit ' + res.statusCode));
        const body = Buffer.concat(chunks);
        if (raw) return resolve(body);
        try { resolve(JSON.parse(body.toString('utf8'))); } catch { reject(new LcuError('PARSE', 'Ungültige Antwort vom Client')); }
      });
    });
    req.on('timeout', () => req.destroy(new LcuError('TIMEOUT', 'Zeitüberschreitung')));
    req.on('error', e => reject(e instanceof LcuError ? e : new LcuError('OFFLINE', 'Client nicht erreichbar')));
    req.end();
  });
}

module.exports = { readLockfile, installFound, get, LcuError, ALLOWED };
