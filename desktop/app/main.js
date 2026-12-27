const { app, BrowserWindow, session, desktopCapturer, shell, ipcMain, net } = require('electron');
const path = require('path');
const fs = require('fs');
const zlib = require('zlib');
// Handheld build (Legion Go S): opens full screen with big touch controls and the game controller on
let HANDHELD = process.argv.includes('--handheld');
try { HANDHELD = HANDHELD || !!require('../package.json').chopLabHandheld; } catch (e) {}
let mainWin = null, loopWin = null;

function createWindow() {
  const win = mainWin = new BrowserWindow({
    width: 1440, height: 940, minWidth: 900, minHeight: 600, fullscreen: HANDHELD, backgroundColor: '#0E0F12', title: 'Chop Lab',
    icon: path.join(__dirname, 'icon.png'), autoHideMenuBar: true,
    webPreferences: { preload: path.join(__dirname, 'preload.js'), contextIsolation: true, sandbox: true, autoplayPolicy: 'no-user-gesture-required' }
  });
  win.loadFile(path.join(__dirname, 'index.html'), HANDHELD ? { hash: 'find', query: { handheld: '1' } } : { hash: 'find' });
  win.webContents.setVisualZoomLevelLimits(1, 1); // no accidental pinch-zoom on the touchscreen
  // F11 toggles full screen (handy on the Go S when you want the Windows taskbar back)
  win.webContents.on('before-input-event', (e, inp) => { if (inp.type === 'keyDown' && inp.key === 'F11') { win.setFullScreen(!win.isFullScreen()); e.preventDefault(); } });
  win.webContents.setWindowOpenHandler(({ url }) => { if (/^https:\/\//.test(url)) shell.openExternal(url); return { action: 'deny' }; });
  win.webContents.on('will-navigate', (e, url) => { if (!url.startsWith('file://')) { e.preventDefault(); if (/^https:\/\//.test(url)) shell.openExternal(url); } });
  win.on('closed', () => { mainWin = null; if (loopWin) loopWin.close(); });
}

/* ---------- loop browser: Looperman / Freesound in a built-in browser; downloads go straight into Chop Lab ---------- */
const AUDIO = /\.(wav|mp3|aiff?|flac|ogg|m4a)$/i;
const LOOP_DIR = () => path.join(app.getPath('music'), 'Chop Lab', 'Loops');
function uniquePath(dir, name) {
  name = name.replace(/[<>:"/\\|?*\x00-\x1f]/g, '_').slice(0, 150) || 'loop';
  let p = path.join(dir, name), n = 2;
  const ext = path.extname(name), stem = name.slice(0, name.length - ext.length);
  while (fs.existsSync(p)) p = path.join(dir, `${stem} (${n++})${ext}`);
  return p;
}
// audio files inside a zip (loop packs), read with the central directory
function unzipAudio(buf) {
  const out = [];
  let eocd = -1;
  for (let i = buf.length - 22; i >= Math.max(0, buf.length - 65557); i--) if (buf.readUInt32LE(i) === 0x06054b50) { eocd = i; break; }
  if (eocd < 0) return out;
  const count = buf.readUInt16LE(eocd + 10);
  let p = buf.readUInt32LE(eocd + 16);
  for (let k = 0; k < count && p + 46 <= buf.length; k++) {
    if (buf.readUInt32LE(p) !== 0x02014b50) break;
    const method = buf.readUInt16LE(p + 10), csize = buf.readUInt32LE(p + 20), usize = buf.readUInt32LE(p + 24);
    const nlen = buf.readUInt16LE(p + 28), elen = buf.readUInt16LE(p + 30), clen = buf.readUInt16LE(p + 32), lho = buf.readUInt32LE(p + 42);
    const name = buf.slice(p + 46, p + 46 + nlen).toString('utf8');
    p += 46 + nlen + elen + clen;
    if (!AUDIO.test(name) || /(^|\/)__MACOSX\//.test(name) || /(^|\/)\._/.test(name) || usize > 200e6) continue;
    const ds = lho + 30 + buf.readUInt16LE(lho + 26) + buf.readUInt16LE(lho + 28), raw = buf.slice(ds, ds + csize);
    try { out.push({ name: path.basename(name), bytes: method === 0 ? raw : method === 8 ? zlib.inflateRawSync(raw) : null }); } catch (e) {}
  }
  return out.filter(f => f.bytes);
}
// who made it: read from the page the download started on (best effort; the page link is always kept)
const CREDIT_JS = `(() => {
  const u = location.href, host = location.hostname.replace(/^www\\./, '');
  const h1 = document.querySelector('h1'), t = (h1 && h1.textContent.trim()) || document.title;
  let author = '', license = '';
  if (/freesound\\.org$/.test(host)) {
    const m = location.pathname.match(/\\/people\\/([^/]+)\\//); author = m ? decodeURIComponent(m[1]) : '';
    const l = document.querySelector('a[href*="creativecommons.org"]'); license = l ? l.href : '';
  } else {
    let box = h1; for (let i = 0; i < 4 && box && box.parentElement; i++) box = box.parentElement;
    const a = (box && box.querySelector('a[href*="/users/profile/"]')) || null; author = a ? a.textContent.trim() : '';
  }
  return { site: /freesound/.test(host) ? 'Freesound' : /looperman/.test(host) ? 'Looperman' : host, title: t.slice(0, 160), author: author.slice(0, 80), url: u, license };
})()`;
function setupLoopSession() {
  const ses = session.fromPartition('persist:loops');
  ses.setPermissionRequestHandler((wc, perm, cb) => cb(false));
  ses.on('will-download', (e, item, wc) => {
    const dir = LOOP_DIR(); fs.mkdirSync(dir, { recursive: true });
    const file = uniquePath(dir, item.getFilename());
    item.setSavePath(file);
    const name = path.basename(file);
    const creditP = (wc && !wc.isDestroyed() ? wc.executeJavaScript(CREDIT_JS, true) : Promise.resolve(null)).catch(() => null)
      .then(c => c || { site: 'Web', title: name, author: '', url: item.getURL(), license: '' });
    const say = (state, extra) => { if (loopWin && !loopWin.isDestroyed()) loopWin.webContents.send('loops:status', Object.assign({ name, state }, extra || {})); };
    say('downloading');
    item.on('updated', () => say('downloading', { pct: item.getTotalBytes() ? Math.round(100 * item.getReceivedBytes() / item.getTotalBytes()) : null }));
    item.once('done', async (ev, state) => {
      if (state !== 'completed') return say('failed');
      const credit = await creditP;
      let files = [];
      try {
        const buf = fs.readFileSync(file);
        if (/\.zip$/i.test(name)) files = unzipAudio(buf);
        else if (AUDIO.test(name)) files = [{ name, bytes: buf }];
      } catch (err) {}
      if (!files.length) return say('skipped', { why: 'No audio in this download (saved in Music › Chop Lab › Loops)' });
      for (const f of files.slice(0, 64)) if (mainWin && !mainWin.isDestroyed()) mainWin.webContents.send('loops:file', { name: f.name, bytes: new Uint8Array(f.bytes), credit });
      say('added', { count: files.length });
    });
  });
}
function openLoopBrowser(url) {
  if (!/^https:\/\//.test(url || '')) url = 'https://www.looperman.com/loops';
  if (loopWin && !loopWin.isDestroyed()) { loopWin.webContents.send('loops:nav', url); loopWin.show(); loopWin.focus(); return; }
  loopWin = new BrowserWindow({
    width: 1280, height: 900, minWidth: 700, minHeight: 500, fullscreen: HANDHELD, backgroundColor: '#0E0F12', title: 'Chop Lab · Loop browser',
    icon: path.join(__dirname, 'icon.png'), autoHideMenuBar: true, parent: HANDHELD ? undefined : mainWin,
    webPreferences: { preload: path.join(__dirname, 'loops-preload.js'), contextIsolation: true, sandbox: true, webviewTag: true }
  });
  loopWin.loadFile(path.join(__dirname, 'loops.html'), { query: { url, handheld: HANDHELD ? '1' : '0' } });
  loopWin.on('closed', () => { loopWin = null; if (mainWin && !mainWin.isDestroyed()) mainWin.focus(); });
}
app.on('web-contents-created', (e, wc) => {
  // the loop browser's page: only https, no Node, no preload; pop-ups open in the same view
  wc.on('will-attach-webview', (ev, prefs, params) => {
    delete prefs.preload; prefs.nodeIntegration = false; prefs.contextIsolation = true; prefs.sandbox = true;
    if (params.partition !== 'persist:loops' || !/^https:\/\//.test(params.src || '')) ev.preventDefault();
  });
  if (wc.getType() === 'webview') wc.setWindowOpenHandler(({ url }) => { if (/^https:\/\//.test(url)) wc.loadURL(url); return { action: 'deny' }; });
});
ipcMain.handle('loops:open', (e, url) => openLoopBrowser(url));
ipcMain.on('loops:close', () => { if (loopWin) loopWin.close(); });

/* ---------- Freesound API (official; the user's own API key) ---------- */
ipcMain.handle('fs:get', async (e, { apiPath, params, key }) => {
  if (!/^\/apiv2\/[a-z0-9/_-]+\/$/.test(apiPath || '')) throw new Error('bad path');
  const u = new URL('https://freesound.org' + apiPath);
  for (const [k, v] of Object.entries(params || {})) u.searchParams.set(k, String(v));
  const r = await net.fetch(u.toString(), { headers: { Authorization: 'Token ' + String(key || '') } });
  const text = await r.text();
  let json = null; try { json = JSON.parse(text); } catch (err) {}
  return { status: r.status, json };
});
ipcMain.handle('fs:bytes', async (e, url) => {
  const u = new URL(url);
  if (u.protocol !== 'https:' || !/(^|\.)freesound\.org$/.test(u.hostname)) throw new Error('bad url');
  const r = await net.fetch(u.toString());
  if (!r.ok) throw new Error('HTTP ' + r.status);
  return new Uint8Array(await r.arrayBuffer());
});

app.whenReady().then(() => {
  session.defaultSession.setPermissionRequestHandler((wc, perm, cb) => cb(['media', 'display-capture', 'clipboard-sanitized-write'].includes(perm)));
  // "Capture system audio": hand the page the primary screen plus Windows loopback audio, no picker needed
  session.defaultSession.setDisplayMediaRequestHandler((req, cb) => {
    desktopCapturer.getSources({ types: ['screen'] }).then(src => cb({ video: src[0], audio: 'loopback' })).catch(() => cb({}));
  });
  setupLoopSession();
  createWindow();
  app.on('activate', () => { if (BrowserWindow.getAllWindows().length === 0) createWindow(); });
});
app.on('window-all-closed', () => { if (process.platform !== 'darwin') app.quit(); });
