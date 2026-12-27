const { app, BrowserWindow, session, desktopCapturer, shell } = require('electron');
const path = require('path');
// Handheld build (Legion Go S): opens full screen with big touch controls and the game controller on
let HANDHELD = process.argv.includes('--handheld');
try { HANDHELD = HANDHELD || !!require('../package.json').chopLabHandheld; } catch (e) {}
function createWindow() {
  const win = new BrowserWindow({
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
}
app.whenReady().then(() => {
  session.defaultSession.setPermissionRequestHandler((wc, perm, cb) => cb(['media', 'display-capture', 'clipboard-sanitized-write'].includes(perm)));
  // "Capture system audio": hand the page the primary screen plus Windows loopback audio, no picker needed
  session.defaultSession.setDisplayMediaRequestHandler((req, cb) => {
    desktopCapturer.getSources({ types: ['screen'] }).then(src => cb({ video: src[0], audio: 'loopback' })).catch(() => cb({}));
  });
  createWindow();
  app.on('activate', () => { if (BrowserWindow.getAllWindows().length === 0) createWindow(); });
});
app.on('window-all-closed', () => { if (process.platform !== 'darwin') app.quit(); });
