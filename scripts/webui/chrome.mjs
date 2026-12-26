// Drives a private headless Chrome over its debugging socket for scripts/test-webui.sh
// (node's built-in WebSocket, no packages). Own temporary profile, removed on close.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

export async function startChrome(bin, more = []) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'pocketos-webui-'));
  const args = ['--headless=new', '--remote-debugging-port=0', '--user-data-dir=' + dir, '--no-first-run', '--disable-background-networking', '--disable-component-update', '--disable-sync', '--disable-extensions', '--use-mock-keychain', '--mute-audio', ...more];
  if (process.getuid && process.getuid() === 0) args.push('--no-sandbox');
  const proc = spawn(bin, [...args, 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
  const gone = new Promise((ok) => proc.once('exit', ok));
  const close = async () => {
    if (proc.exitCode == null && proc.signalCode == null) proc.kill();
    await Promise.race([gone, new Promise((ok) => setTimeout(ok, 3000))]);
    if (proc.exitCode == null && proc.signalCode == null) { proc.kill('SIGKILL'); await gone; }
    for (let i = 0; i < 25; i++) { // Chrome's helpers may still write for a moment after it is gone
      try { fs.rmSync(dir, { recursive: true, force: true }); return; } catch { await new Promise((ok) => setTimeout(ok, 200)); }
    }
    console.error('could not remove ' + dir);
  };
  try {
    const url = await new Promise((ok, no) => {
      let s = ''; const t = setTimeout(() => no(new Error('Chrome did not start: ' + s.slice(-300))), 20000);
      proc.stderr.on('data', (d) => { s += d; const m = /ws:\/\/\S+/.exec(s); if (m) { clearTimeout(t); ok(m[0]); } });
      proc.once('exit', () => { clearTimeout(t); no(new Error('Chrome stopped: ' + s.slice(-300))); });
      proc.once('error', (e) => { clearTimeout(t); no(e); });
    });
    const ws = new WebSocket(url), wait = new Map(); const onEvent = new Map(); let id = 0;
    await new Promise((ok, no) => { ws.onopen = ok; ws.onerror = () => no(new Error('no debugging socket')); });
    ws.onmessage = (e) => { const m = JSON.parse(e.data); if (!m.id) { const f = onEvent.get(m.sessionId); if (f) f(m); return; } const [ok, no] = wait.get(m.id); wait.delete(m.id); if (m.error) no(new Error(m.error.message)); else ok(m.result); };
    const raw = (method, params, sessionId) => new Promise((ok, no) => { wait.set(++id, [ok, no]); ws.send(JSON.stringify({ id, method, params: params || {}, sessionId })); });
    // tab(): another page of the same browser (the same cookies)
    const tab = async () => {
    const { targetId } = await raw('Target.createTarget', { url: 'about:blank' });
    const { sessionId } = await raw('Target.attachToTarget', { targetId, flatten: true });
    const cmd = (m, p) => raw(m, p, sessionId), errors = [];
    onEvent.set(sessionId, (m) => {
      if (m.method === 'Runtime.exceptionThrown') { const d = m.params.exceptionDetails; errors.push(((d.exception && d.exception.description) || d.text).split('\n').slice(0, 2).join(' ')); }
      if (m.method === 'Log.entryAdded' && m.params.entry.source === 'security') errors.push(m.params.entry.text.slice(0, 200)); // a blocked inline style or script
    });
    for (const d of ['Page', 'Runtime', 'Log']) await cmd(d + '.enable');
    return {
      close, errors, tab, cmd,
      shut: () => raw('Target.closeTarget', { targetId }),
      front: () => raw('Target.activateTarget', { targetId }),
      // A real tap: what the browser's autoplay rules ask for.
      click: async (css) => {
        const r = await cmd('Runtime.evaluate', { expression: `(() => { const e = document.querySelector(${JSON.stringify(css)}); if (!e) return null; e.scrollIntoView({ block: 'center' }); const b = e.getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()`, returnByValue: true });
        if (!r.result.value) throw new Error('nothing to click: ' + css);
        const [x, y] = r.result.value; for (const type of ['mousePressed', 'mouseReleased']) await cmd('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
      },
      size: (width, height, mobile) => cmd('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 1, mobile }),
      open: (u) => cmd('Page.navigate', { url: 'about:blank' }).then(() => cmd('Page.navigate', { url: u })),
      ev: async (expression) => { const r = await cmd('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true }); if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception.description || r.exceptionDetails.text); return r.result.value; },
      type: (text) => cmd('Input.insertText', { text }),
      key: async (key, vk, text, modifiers) => { for (const type of ['keyDown', 'keyUp']) await cmd('Input.dispatchKeyEvent', { type, key, code: key, windowsVirtualKeyCode: vk, modifiers, text: type === 'keyDown' ? text : undefined }); },
      shot: async (file) => fs.writeFileSync(file, Buffer.from((await cmd('Page.captureScreenshot', { format: 'png' })).data, 'base64')),
    };
    };
    return await tab();
  } catch (e) { await close(); throw e; }
}
