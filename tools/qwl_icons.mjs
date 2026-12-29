#!/usr/bin/env node
// Render the QWLeague UI's SVG icons to PNGs through a headless Chrome.
//
//   node tools/qwl_icons.mjs <qwleague/frontend> <gamedir> [--cdp http://localhost:9222]
//
// Sources: every `{#snippet iName()} <svg>…</svg>` in the web app's
// LeftNav.svelte (so nav icons stay identical to the site), the EXTRA icons
// below, and static/qwl-logo-anim.svg (the nav logo). Writes
// <gamedir>/gfx/qwl/icon-<name>.png (96px, white on transparent — the UI
// tints by alpha), _logo-mark-raw.png and _logo-splash-raw.png, which
// qwl_assets.py trims into logo-mark.png and logo-splash.png.
//
// Needs a Chrome with remote debugging. From WSL, if none is listening this
// starts the Windows one headless:
//   chrome.exe --headless=new --remote-debugging-port=9222 --remote-allow-origins=*
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';

const [frontend, gamedir] = process.argv.slice(2);
const cdpArg = process.argv.indexOf('--cdp');
const CDP = cdpArg > 0 ? process.argv[cdpArg + 1] : 'http://localhost:9222';
if (!frontend || !gamedir) {
  console.error('usage: node tools/qwl_icons.mjs <frontend> <gamedir> [--cdp url]');
  process.exit(1);
}

// LeftNav snippet name -> icon name in the client
const RENAME = {
  iLadder: 'ladder', iRecent: 'recent', iActiveGames: 'active', iProfile: 'profile', iStudio: 'clips',
  iChangelog: 'changelog', iShop: 'shop', iClans: 'clans', iTournaments: 'tournaments',
  iSchedule: 'schedule', iPlay: 'play-nav', iFeedback: 'feedback', iFaq: 'faq',
};

// An icon's <svg>: these attributes, `extra`'s in place of any it names (written
// twice, an attribute would keep its first: the HTML parser drops the second).
const SVG_ATTRS = { fill: 'none', stroke: 'currentColor', 'stroke-width': '1.4', 'stroke-linecap': 'round', 'stroke-linejoin': 'round' };
const S = (d, extra = '') => {
  const attrs = { ...SVG_ATTRS };
  for (const [, k, v] of extra.matchAll(/([\w-]+)="([^"]*)"/g)) attrs[k] = v;
  return `<svg viewBox="0 0 16 16" ${Object.entries(attrs).map(([k, v]) => `${k}="${v}"`).join(' ')}>${d}</svg>`;
};
const EXTRA = {
  users: S('<circle cx="6" cy="5.5" r="2.2"/><path d="M2.5 13c0-2 1.6-3.4 3.5-3.4S9.5 11 9.5 13"/><circle cx="11" cy="6" r="1.8"/><path d="M11 9.6c1.6 0 2.8 1.2 2.8 3.4"/>'),
  friends: S('<circle cx="5.5" cy="5.5" r="2.2"/><path d="M1.8 13c0-2 1.7-3.5 3.7-3.5S9.2 11 9.2 13"/><circle cx="11" cy="6" r="1.8"/><path d="M10.5 9.6c2 0 3.5 1.3 3.5 3.4"/>'),
  plus: S('<path d="M8 3.5v9M3.5 8h9"/>'),
  check: S('<path d="M3.5 8.5l3 3 6-6.5"/>'),
  bell: S('<path d="M4 11V7.5a4 4 0 0 1 8 0V11l1 1.5H3z"/><path d="M6.5 14a1.5 1.5 0 0 0 3 0"/>'),
  map: S('<path d="M2 4l4-1.5 4 1.5 4-1.5v9.5l-4 1.5-4-1.5-4 1.5zM6 2.5v9.5M10 4v9.5"/>'),
  chevron: S('<path d="M6 3.5L10.5 8 6 12.5"/>'),
  'chevron-left': S('<path d="M10 3.5L5.5 8 10 12.5"/>'),
  'chevron-up': S('<path d="M3.5 10L8 5.5 12.5 10"/>'),
  pause: S('<rect x="4" y="3" width="2.8" height="10" rx=".6"/><rect x="9.2" y="3" width="2.8" height="10" rx=".6"/>', 'fill="currentColor" stroke="none"'),
  'skip-back': S('<path d="M3.2 8a4.8 4.8 0 1 0 1.5-3.5"/><path d="M4.4 2.2v2.6H7"/>'),
  'skip-fwd': S('<path d="M12.8 8a4.8 4.8 0 1 1-1.5-3.5"/><path d="M11.6 2.2v2.6H9"/>'),
  restart: S('<path d="M3 8a5 5 0 1 0 1.6-3.7"/><path d="M3.6 1.8v3h3"/><path d="M6.8 5.9v4.2L10.2 8z" fill="currentColor" stroke="none"/>'),
  eye2: S('<path d="M1.5 8s2.4-4.2 6.5-4.2S14.5 8 14.5 8s-2.4 4.2-6.5 4.2S1.5 8 1.5 8Z"/><circle cx="8" cy="8" r="1.9" fill="currentColor"/>'),
  flame: S('<path d="M8 2.5c.5 2 2.8 3 2.8 6a2.8 2.8 0 0 1-5.6 0c0-1.2.6-2 1.1-2.6.2 1 .7 1.4 1.2 1.6C7.2 6 7.4 4 8 2.5z"/>'),
  gear: S('<circle cx="8" cy="8" r="2.2"/><path d="M8 1.8v1.6M8 12.6v1.6M1.8 8h1.6M12.6 8h1.6M3.6 3.6l1.1 1.1M11.3 11.3l1.1 1.1M3.6 12.4l1.1-1.1M11.3 4.7l1.1-1.1"/><circle cx="8" cy="8" r="5.2"/>'),
  power: S('<path d="M8 2v5.4"/><path d="M4.9 4.1a5 5 0 1 0 6.2 0"/>'),
  coin: S('<circle cx="8" cy="8" r="5.5"/><path d="M8 5v6M6 6.5h3a1 1 0 0 1 0 2H7a1 1 0 0 0 0 2h3"/>'),
  star: S('<path d="M8 2.2l1.6 3.3 3.6.5-2.6 2.5.6 3.6L8 10.4l-3.2 1.7.6-3.6L2.8 6l3.6-.5z"/>'),
  'star-fill': S('<path d="M8 2.2l1.6 3.3 3.6.5-2.6 2.5.6 3.6L8 10.4l-3.2 1.7.6-3.6L2.8 6l3.6-.5z"/>', 'fill="currentColor"'),   // a lead's (the match report's)
  eye: S('<path d="M1.5 8s2.4-4.2 6.5-4.2S14.5 8 14.5 8s-2.4 4.2-6.5 4.2S1.5 8 1.5 8Z"/><circle cx="8" cy="8" r="1.9"/>'),
  alert: S('<path d="M8 2.3L14.2 13H1.8z"/><path d="M8 6.4v3.1"/><circle cx="8" cy="11.3" r=".55" fill="currentColor" stroke="none"/>'),
  offline: S('<path d="M1.8 6.2a9 9 0 0 1 12.4 0M4 8.6a5.8 5.8 0 0 1 8 0M6.2 11a2.6 2.6 0 0 1 3.6 0"/><path d="M2.5 2.5l11 11"/>'),
  // voice chat (qwl_match_voice.c): your mic, your ears, in or out of the room
  mic: S('<rect x="6" y="1.8" width="4" height="7.6" rx="2"/><path d="M3.6 7.4a4.4 4.4 0 0 0 8.8 0M8 11.8v2.4M5.8 14.2h4.4"/>'),
  'mic-off': S('<rect x="6" y="1.8" width="4" height="7.6" rx="2"/><path d="M3.6 7.4a4.4 4.4 0 0 0 8.8 0M8 11.8v2.4M5.8 14.2h4.4"/><path d="M2.2 2.2l11.6 11.6"/>'),
  headset: S('<path d="M2.8 10V8a5.2 5.2 0 0 1 10.4 0v2"/><rect x="2" y="9" width="3" height="4.6" rx="1"/><rect x="11" y="9" width="3" height="4.6" rx="1"/>'),
  'headset-off': S('<path d="M2.8 10V8a5.2 5.2 0 0 1 10.4 0v2"/><rect x="2" y="9" width="3" height="4.6" rx="1"/><rect x="11" y="9" width="3" height="4.6" rx="1"/><path d="M2.2 2.2l11.6 11.6"/>'),
  // Settings > VOICE's ways of talking: a button pressed, the voice heard, the mic always sounding
  'push-to-talk': S('<path d="M8 1.2v2.4M4 2.6l1.4 1.8M12 2.6l-1.4 1.8"/><path d="M5 9.4V8.2a3 1.2 0 0 1 6 0v1.2"/><ellipse cx="8" cy="8.2" rx="3" ry="1.2" fill="currentColor"/><path d="M1.8 10.6c0-1 2.8-1.6 6.2-1.6s6.2.6 6.2 1.6v1.6c0 1-2.8 1.8-6.2 1.8s-6.2-.8-6.2-1.8z"/>'),
  wave: S('<path d="M2 7v2M4.8 5v6M7.6 2.5v11M10.4 4.5v7M13.2 6.5v3"/>'),
  'open-mic': S('<rect x="6.2" y="1.8" width="3.6" height="7" rx="1.8"/><path d="M4.4 7.4a3.6 3.6 0 0 0 7.2 0M8 11v2.8M6.2 13.8h3.6"/><path d="M2.6 4a5.8 5.8 0 0 0 0 6.4M13.4 4a5.8 5.8 0 0 1 0 6.4"/>'),
  'voice-leave': S('<path d="M1.6 9.6c3.6-3.2 9.2-3.2 12.8 0l-1.5 2.1-2.4-.9V9.1a6.4 6.4 0 0 0-5 0v1.7l-2.4.9z"/>', 'fill="currentColor" stroke="none"'),
  lock: S('<rect x="3.5" y="7" width="9" height="6.5" rx="1.2"/><path d="M5.5 7V5.2a2.5 2.5 0 0 1 5 0V7"/>'),
  smile: S('<circle cx="8" cy="8" r="5.8"/><path d="M5.6 9.4c.6.9 1.4 1.4 2.4 1.4s1.8-.5 2.4-1.4"/><circle cx="6" cy="6.6" r=".7" fill="currentColor"/><circle cx="10" cy="6.6" r=".7" fill="currentColor"/>'),
  film: S('<rect x="2" y="3" width="12" height="10" rx="1.5"/><path d="M2 6h12M2 10h12M5 3v3M8 3v3M11 3v3M5 10v3M8 10v3M11 10v3"/>'),
  trash: S('<path d="M2.8 4.5h10.4M6.2 4.5V3h3.6v1.5M4.3 4.5l.7 8.5h6l.7-8.5M6.8 7v3.8M9.2 7v3.8"/>'),
  // the sign-in's providers, their marks as the web app's GoogleButton / DiscordButton draw them:
  // Google's G in its own colours (drawn as it is, not tinted), Discord's in white
  google: '<svg viewBox="0 0 18 18"><path fill="#4285F4" d="M17.64 9.2c0-.64-.06-1.25-.16-1.84H9v3.48h4.84a4.14 4.14 0 0 1-1.8 2.72v2.26h2.92c1.7-1.57 2.68-3.88 2.68-6.62Z"/>' +
    '<path fill="#34A853" d="M9 18c2.43 0 4.47-.8 5.96-2.18l-2.92-2.26c-.8.54-1.84.86-3.04.86-2.34 0-4.32-1.58-5.03-3.7H.96v2.33A9 9 0 0 0 9 18Z"/>' +
    '<path fill="#FBBC05" d="M3.97 10.72a5.4 5.4 0 0 1 0-3.44V4.95H.96a9 9 0 0 0 0 8.1l3.01-2.33Z"/>' +
    '<path fill="#EA4335" d="M9 3.58c1.32 0 2.5.45 3.44 1.35l2.58-2.58C13.46.89 11.43 0 9 0A9 9 0 0 0 .96 4.95l3.01 2.33C4.68 5.16 6.66 3.58 9 3.58Z"/></svg>',
  discord: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M20.317 4.369A19.79 19.79 0 0 0 15.432 3a13.6 13.6 0 0 0-.617 1.27 18.27 18.27 0 0 0-5.633 0A13.4 13.4 0 0 0 8.563 3a19.74 19.74 0 0 0-4.886 1.372C.533 9.046-.32 13.604.099 18.097a19.9 19.9 0 0 0 6.066 3.058c.492-.67.93-1.382 1.307-2.13a12.9 12.9 0 0 1-2.06-.99c.173-.127.342-.26.505-.395a14.2 14.2 0 0 0 12.166 0c.165.14.334.272.505.395-.658.39-1.349.722-2.063.991.377.747.815 1.459 1.307 2.129a19.84 19.84 0 0 0 6.07-3.058c.492-5.21-.838-9.726-3.51-13.728ZM8.02 15.331c-1.183 0-2.157-1.086-2.157-2.42 0-1.333.955-2.42 2.157-2.42 1.21 0 2.176 1.096 2.157 2.42 0 1.334-.955 2.42-2.157 2.42Zm7.975 0c-1.183 0-2.157-1.086-2.157-2.42 0-1.333.955-2.42 2.157-2.42 1.21 0 2.176 1.096 2.157 2.42 0 1.334-.946 2.42-2.157 2.42Z"/></svg>',
};

function navIcons() {
  const src = fs.readFileSync(path.join(frontend, 'src/lib/components/LeftNav.svelte'), 'utf8');
  const out = {};
  const re = /\{#snippet (\w+)\(\)\}\s*(?:<!--[\s\S]*?-->\s*)*(<svg[\s\S]*?<\/svg>)\s*\{\/snippet\}/g;
  for (const m of src.matchAll(re)) {
    if (RENAME[m[1]]) out[RENAME[m[1]]] = m[2].replace(/class="[^"]*"/g, '');
  }
  return out;
}

async function cdpReady() {
  try { await (await fetch(`${CDP}/json/version`)).json(); return true; } catch { return false; }
}

async function ensureChrome() {
  if (await cdpReady()) return;
  const chrome = 'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe';
  // $env:TEMP must expand inside PowerShell, so the arguments are built there.
  execFileSync('powershell.exe', ['-NoProfile', '-Command',
    `Start-Process -FilePath '${chrome}' -ArgumentList @('--headless=new','--disable-gpu','--remote-debugging-port=9222','--remote-allow-origins=*',("--user-data-dir=" + $env:TEMP + "\\qwl-icons-chrome"),'about:blank')`],
    { timeout: 20000 });
  for (let i = 0; i < 40 && !(await cdpReady()); i++) await new Promise((r) => setTimeout(r, 250));
  if (!(await cdpReady())) throw new Error(`no Chrome DevTools at ${CDP}`);
}

async function session() {
  const t = await (await fetch(`${CDP}/json/new?about:blank`, { method: 'PUT' })).json();
  const ws = new WebSocket(t.webSocketDebuggerUrl);
  await new Promise((r) => (ws.onopen = r));
  let id = 0; const pending = new Map();
  ws.onmessage = (e) => { const m = JSON.parse(e.data); if (m.id) { pending.get(m.id)?.(m); pending.delete(m.id); } };
  const send = (method, params = {}) => new Promise((r) => { const i = ++id; pending.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const close = async () => { ws.close(); await fetch(`${CDP}/json/close/${t.id}`); };
  return { send, close };
}

async function main() {
  await ensureChrome();
  const icons = { ...navIcons(), ...EXTRA };
  const names = Object.keys(icons);
  const cell = 64; // CSS px; captured at 2x -> 96px icon with a 16px trim
  const html = '<!doctype html><meta charset="utf-8"><style>html,body{margin:0;background:transparent}' +
    'div{position:absolute;width:48px;height:48px;color:#fff}svg{width:48px;height:48px}</style>' +
    names.map((n, i) => `<div style="left:${(i % 8) * cell + 8}px;top:${Math.floor(i / 8) * cell + 8}px">${icons[n]}</div>`).join('');

  const out = path.join(gamedir, 'gfx', 'qwl');
  fs.mkdirSync(out, { recursive: true });
  const { send, close } = await session();
  await send('Emulation.setDeviceMetricsOverride', { width: 8 * cell, height: Math.ceil(names.length / 8) * cell + 260, deviceScaleFactor: 2, mobile: false });
  await send('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } });
  await send('Page.enable');
  await send('Page.navigate', { url: 'data:text/html;base64,' + Buffer.from(html).toString('base64') });
  await new Promise((r) => setTimeout(r, 800));
  for (const [i, n] of names.entries()) {
    const clip = { x: (i % 8) * cell + 8, y: Math.floor(i / 8) * cell + 8, width: 48, height: 48, scale: 1 };
    const shot = await send('Page.captureScreenshot', { format: 'png', clip, fromSurface: true });
    fs.writeFileSync(path.join(out, `icon-${n}.png`), Buffer.from(shot.result.data, 'base64'));
  }

  // nav logo: the site's animated SVG, captured once it has settled
  const svg = fs.readFileSync(path.join(frontend, 'static/qwl-logo-anim.svg'));
  const logoHtml = `<!doctype html><style>html,body{margin:0;background:transparent;overflow:hidden}img{display:block}</style><img src="data:image/svg+xml;base64,${svg.toString('base64')}" style="width:180px;height:198px;margin:11px 10px">`;
  await send('Emulation.setDeviceMetricsOverride', { width: 200, height: 220, deviceScaleFactor: 2, mobile: false });
  await send('Page.navigate', { url: 'data:text/html;base64,' + Buffer.from(logoHtml).toString('base64') });
  await new Promise((r) => setTimeout(r, 2500));
  const logo = await send('Page.captureScreenshot', { format: 'png', fromSurface: true });
  fs.writeFileSync(path.join(out, '_logo-mark-raw.png'), Buffer.from(logo.result.data, 'base64'));
  // ...and large, for the splash the client opens on (its 4K size: no scaling up)
  const bigHtml = logoHtml.replace('width:180px;height:198px;margin:11px 10px', 'width:520px;height:572px;margin:24px 20px');
  await send('Emulation.setDeviceMetricsOverride', { width: 560, height: 620, deviceScaleFactor: 2, mobile: false });
  await send('Page.navigate', { url: 'data:text/html;base64,' + Buffer.from(bigHtml).toString('base64') });
  await new Promise((r) => setTimeout(r, 2500));
  const big = await send('Page.captureScreenshot', { format: 'png', fromSurface: true });
  fs.writeFileSync(path.join(out, '_logo-splash-raw.png'), Buffer.from(big.result.data, 'base64'));
  await close();
  console.log(`rendered ${names.length} icons + logo into ${out}`);
}

main().catch((e) => { console.error(e.message); process.exit(1); });
