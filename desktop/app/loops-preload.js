const { contextBridge, ipcRenderer } = require('electron');
contextBridge.exposeInMainWorld('loopBrowser', {
  onStatus: cb => ipcRenderer.on('loops:status', (e, s) => cb(s)),
  onNav: cb => ipcRenderer.on('loops:nav', (e, url) => cb(url)),
  close: () => ipcRenderer.send('loops:close')
});
