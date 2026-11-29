'use strict';
const { contextBridge, ipcRenderer } = require('electron');

const call = async (name, ...args) => {
  const r = await ipcRenderer.invoke(name, ...args);
  if (!r.ok) throw new Error(r.error);
  return r.value;
};

contextBridge.exposeInMainWorld('api', {
  init: () => call('init'),
  load: () => call('load'),
  champions: () => call('champions'),
  settings: patch => call('settings', patch),
  pickDir: () => call('pickDir'),
  openRules: () => call('openRules'),
});
