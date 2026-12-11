const { contextBridge } = require('electron');
contextBridge.exposeInMainWorld('chopLabDesktop', { platform: process.platform });
