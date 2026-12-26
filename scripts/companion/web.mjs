// What the browser parts of scripts/test-companion.sh do to the page: pair, wait, press the keys of the bottom bar,
// send the sound somewhere. The page is found by names a person reads, so a new layout breaks little here.
import { sleep, until } from './rig.mjs';

export const ready = (p) => until('the player', () => p.ev(`typeof PL !== 'undefined' && !!PL.m && PL.m.available && !!PL.r`).catch(() => false), 8000);
export async function pair(R, p, name) {
  await p.size(1280, 860, false); await p.open(R.url); await until('PIN page', () => p.ev(`!!document.querySelector('.pin input')`).catch(() => false));
  await p.ev(`document.querySelector('.pin input').focus()`); await p.type(await R.pin());
  await until('the name', () => p.ev(`!!document.querySelector('.pair input[aria-label="Name of this browser"]')`)); await p.ev(`document.querySelector('.pair input').value = ${JSON.stringify(name || 'Test browser')}; document.querySelector('.pair .pri').click(); undefined`); await ready(p);
}
export const au = (p) => p.ev('({ t: OUTPUT.a.currentTime, on: !OUTPUT.a.paused, where: PL.where(), here: PL.here(), film: PL.film(), title: PL.cur() && PL.cur().title, vol: OUTPUT.a.volume, file: OUTPUT.file, id: OUTPUT.id, idx: PL.m.idx, uids: S.queue && S.queue.map((x) => x.uid).join() })');
export const plays = (p, title, ms = 8000) => until('it plays ' + title, async () => { const a = await au(p); if (!a.on || a.title !== title) return false; await sleep(80); return (await au(p)).t > a.t; }, ms).catch(async (e) => { throw new Error(e.message + ' ' + JSON.stringify(await p.ev('({ s: PL.state().k, cap: PL.state().b, mv: !!PL.moving, w: PL.where(), blocked: OUTPUT.blocked, want: OUTPUT.want, seq: OUTPUT.seq, m: [PL.m.oseq, PL.m.out_err, PL.m.playing, PL.m.title, PL.m.idx], rs: OUTPUT.a.readyState, toast: document.querySelector(".toasts") && document.querySelector(".toasts").textContent, hid: document.hidden })'))); });
export const quiet = (p) => until('it is silent', async () => !(await au(p)).on);
export const press = (p, name) => p.click(`#dock [aria-label=${JSON.stringify(name)}]`);
// Through the picker, as a person does: '' = PocketOS, 'here', or a page's id.
export async function out(p, to) {
  await until('settled', () => p.ev('!PL.moving')); await p.click('#dock .pill'); const id = to === 'here' ? (await au(p)).id : to || 'pocket'; await until('the picker', () => p.ev(`!!document.querySelector('.out[data-k="${id}"]')`)); await p.click(`.out[data-k="${id}"]`);
}
