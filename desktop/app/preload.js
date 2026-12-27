const { contextBridge, ipcRenderer } = require('electron');
contextBridge.exposeInMainWorld('chopLabDesktop', {
  platform: process.platform,
  // loop browser (Looperman, Freesound): downloads arrive through onLoop
  openLoops: url => ipcRenderer.invoke('loops:open', url),
  onLoop: cb => ipcRenderer.on('loops:file', (e, f) => cb(f)),
  // Freesound API with the user's own key
  freesound: (apiPath, params, key) => ipcRenderer.invoke('fs:get', { apiPath, params, key }),
  freesoundBytes: url => ipcRenderer.invoke('fs:bytes', url)
});
