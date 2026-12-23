'use strict';
const $ = id => document.getElementById(id), PAGES = ['board', 'submit', 'mine', 'rules'], CLS = { light: '輕量級', heavy: '重量級' };
const KEY = 'hanabi-arena-token';
let token = localStorage.getItem(KEY), me = null, cls = 'light', key = 'overall', timer = 0, page = '', limits = null;

// 所有伺服器來的文字都用 textContent 放進網頁，不會被當成 HTML
function el(tag, props, ...kids) { const e = document.createElement(tag); for (const [k, v] of Object.entries(props || {})) k === 'class' ? e.className = v : e[k] = v; e.append(...kids.filter(x => x != null)); return e; }
async function api(path, data, auth = true) {
  let r; const h = {}; if (auth && token) h.Authorization = 'Bearer ' + token; if (data) h['Content-Type'] = 'application/json';
  try { r = await fetch(API + '/api/' + path, { method: data ? 'POST' : 'GET', headers: h, body: data && JSON.stringify(data), credentials: 'omit' }); } catch { throw new Error('連不上伺服器，請檢查網路或晚點再試。'); }
  const j = await r.json().catch(() => ({ error: '伺服器回應不正常，請晚點再試。' }));
  if (!r.ok) { if (auth && token && r.status === 401) { signOut(); show(); } throw new Error(j.error); } return j;
}
function signIn(t) { token = t; localStorage.setItem(KEY, t); } function signOut() { token = me = null; localStorage.removeItem(KEY); }
const when = t => { const d = new Date(t * 1000); return `${d.getMonth() + 1}/${d.getDate()} ${String(d.getHours()).padStart(2, '0')}:${String(d.getMinutes()).padStart(2, '0')}`; };

const amount = v => v >= 1e8 ? `${+(v / 1e8).toPrecision(2)} 億` : v >= 1e4 ? `${+(v / 1e4).toPrecision(2)} 萬` : `${v} `;

async function board() {
  const c = cls, k = key; $('boardnote').textContent = '讀取中…';
  try {
    const j = await api(`board?cls=${c}&key=${k}`, null, false); if (c !== cls || k !== key) return;
    const col = [['overall', '總平均'], ['m2', '2 人'], ['m3', '3 人'], ['m4', '4 人'], ['m5', '5 人']], t = $('rank'); t.replaceChildren();
    if (j.rows.length) {
      t.append(el('thead', null, el('tr', null, el('th', null, '#'), el('th', null, '名字'), ...col.map(([, n]) => el('th', { class: 'num' }, n)), el('th', { class: 'num wide' }, '犯規'))));
      t.append(el('tbody', null, ...j.rows.map((r, i) => {
        const se = r.result.map(x => x.se), all = Math.hypot(...se) / 4;
        return el('tr', { class: me && me.name === r.name ? 'me' : '' }, el('td', null, String(i + 1)), el('td', null, r.name, r.title ? el('span', { class: 'strategy' }, r.title) : null),
          ...col.map(([id], q) => el('td', { class: 'num' + (id === k ? ' sorted' : '') }, r[id].toFixed(3), el('span', { class: 'se' }, ' ±' + (q ? se[q - 1] : all).toFixed(3)))), el('td', { class: 'num wide' }, String(r.result.reduce((s, x) => s + x.fouls, 0))));
      })));
    }
    $('boardnote').textContent = (j.rows.length ? `每種人數 ${j.rows[0].games} 局，同一批牌。每人可以有多個策略上榜，同名的只列最好的一次。` : '這個級別還沒有人有成績。') + (j.waiting ? `目前有 ${j.waiting} 份正在評分或排隊。` : '');
  } catch (e) { $('boardnote').textContent = e.message; }
}
function titleView(s) {   // 策略名字，按「改名」後原地編輯
  const box = el('div', { class: 'title' }), view = () => box.replaceChildren(el('b', null, s.title || '未命名'), el('button', { type: 'button', onclick: edit }, '改名'));
  const edit = () => {
    const input = el('input', { value: s.title, maxLength: 30, required: true, autocomplete: 'off', ariaLabel: '策略名字' }), err = el('span', { class: 'error', role: 'alert' });
    const form = el('form', null, input, el('button', null, '儲存'), el('button', { type: 'button', onclick: view }, '取消'), err);
    busy(form, err, async () => { s.title = (await api('title', { id: s.id, title: input.value })).title; view(); });
    input.addEventListener('keydown', e => { if (e.key === 'Escape') view(); });
    box.replaceChildren(form); input.focus(); input.select();
  };
  view(); return box;
}
function subView(s) {
  const st = { queued: s.ahead ? `排隊中，前面還有 ${s.ahead} 份` : '排隊中，下一個就是你', running: '評分中', done: '完成', failed: '沒有通過', error: '系統出錯（不扣次數）' }[s.status];
  const get = el('button', { type: 'button', onclick: async () => { try { const r = await api('source?id=' + s.id), a = el('a', { href: URL.createObjectURL(new Blob([r.source])), download: `sub${s.id}.${r.lang}` }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000); } catch (e) { get.textContent = e.message; } } }, '下載程式');
  const box = el('div', { class: 'sub' }, titleView(s), el('div', { class: 'head' }, el('b', null, '#' + s.id), el('span', null, CLS[s.cls]), el('span', { class: 'st-' + s.status }, st), s.overall != null ? el('b', null, '總平均 ' + s.overall.toFixed(4)) : null, el('span', { class: 'muted' }, when(s.created) + (s.note ? '・' + s.note : '')), get));
  if (s.result) {
    box.append(el('table', null, el('tr', null, ...['人數', '平均', '標準誤', '滿分率', '犯規'].map((x, i) => el('th', { class: i ? 'num' : '' }, x))),
      ...s.result.map(x => el('tr', null, el('td', null, x.players + ' 人'), ...[x.mean.toFixed(4), x.se.toFixed(4), (100 * x.perfect / x.games).toFixed(1) + '%', String(x.fouls)].map(v => el('td', { class: 'num' }, v))))));
    const why = {}; for (const x of s.result) for (const [k, n] of x.why) why[k] = (why[k] || 0) + n; const w = Object.entries(why);
    box.append(el('p', { class: 'muted' }, `單一玩家每局最多用約 ${amount(Math.max(...s.result.map(x => x.max_fuel)))}條指令。` + (w.length ? '犯規原因：' + w.map(([k, n]) => `${k}（${n} 局）`).join('、') + '。' : '')));
  }
  if (s.message) box.append(el('pre', { class: 'log' }, s.message));
  return box;
}
async function refresh() {
  me = await api('me'); limits = me.usage; $('who').textContent = me.name; quota();
  if (!$('subs').querySelector('form')) $('subs').replaceChildren(...(me.subs.length ? me.subs.map(subView) : [el('p', null, '還沒有交過。', el('a', { href: '#submit' }, '去繳交'))]));
  clearTimeout(timer); if (page === 'mine' && me.subs.some(s => s.status === 'queued' || s.status === 'running')) timer = setTimeout(() => document.hidden ? 0 : refresh().catch(() => {}), 15000);
}
function quota() { if (limits) { const q = limits[$('sclass').value]; $('quota').textContent = `${CLS[$('sclass').value]}：24 小時內已交 ${q.used} 次，最多 ${q.limit} 次。${$('sclass').value === 'heavy' ? '重量級要跑很久，建議先用輕量級確認程式沒問題。' : ''}`; } }

function show() {
  const h = location.hash.slice(1); clearTimeout(timer);
  page = PAGES.includes(h) ? h : 'board'; const login = (page === 'submit' || page === 'mine') && !token;
  for (const p of [...PAGES, 'login']) $(p).hidden = p !== (login ? 'login' : page);
  for (const a of document.querySelectorAll('nav a')) a.hash === '#' + page ? a.setAttribute('aria-current', 'page') : a.removeAttribute('aria-current');
  if (page === 'board') board(); else if (!login && page !== 'rules') refresh().catch(e => { if (page === 'mine') $('subs').replaceChildren(el('p', { class: 'error' }, e.message)); else $('quota').textContent = e.message; });
}
const busy = (form, err, f) => form.addEventListener('submit', async e => { e.preventDefault(); const b = form.querySelector('button.primary, button'); b.disabled = true; if (typeof err === 'string') err = $(err); err.textContent = ''; try { await f(); } catch (x) { err.textContent = x.message; } b.disabled = false; });
busy($('reg'), 'regerr', async () => { const r = await api('register', { name: $('name').value }, false); signIn(r.token); show(); });
busy($('have'), 'logerr', async () => { const t = $('token').value.trim(), r = await fetch(API + '/api/me', { headers: { Authorization: 'Bearer ' + t } }).catch(() => null); if (!r) throw new Error('連不上伺服器，請檢查網路或晚點再試。'); if (!r.ok) throw new Error((await r.json()).error); signIn(t); $('token').value = ''; show(); });
busy($('upload'), 'uperr', async () => { await api('subs', { cls: $('sclass').value, lang: 'cpp', source: $('source').value, title: $('title').value }); $('title').value = ''; location.hash = '#mine'; });
$('file').addEventListener('change', async e => { const f = e.target.files[0]; if (!f) return; if (f.size > 262144) { $('uperr').textContent = '檔案超過 256 KB。'; return; } $('uperr').textContent = ''; $('source').value = await f.text(); if (!$('title').value) $('title').value = f.name.replace(/\.[^.]*$/, '').slice(0, 30); });
$('template').addEventListener('click', async () => {
  $('uperr').textContent = ''; if ($('source').value.trim()) { $('uperr').textContent = '請先清空程式碼，才不會蓋掉你寫的內容。'; return; }
  try { const r = await fetch('files/simple.cpp'); if (!r.ok) throw 0; $('source').value = await r.text(); } catch { $('uperr').textContent = '讀不到範本，請重新整理再試。'; }
});
$('sclass').addEventListener('change', quota);
$('logout').addEventListener('click', () => { signOut(); location.hash = '#board'; });
$('copy').addEventListener('click', async () => { try { await navigator.clipboard.writeText(token); $('copied').textContent = '已複製'; } catch { $('copied').textContent = token; } setTimeout(() => $('copied').textContent = '', 8000); });
for (const [id, f] of [['cls', v => cls = v], ['key', v => key = v]]) $(id).addEventListener('click', e => { const b = e.target.closest('button'); if (!b) return; f(b.dataset.v); for (const x of $(id).children) x.setAttribute('aria-pressed', x === b); board(); });
let viewing = '';
const pick = name => { viewing = name; for (const x of $('files').children) x.setAttribute('aria-pressed', x.dataset.v === name); $('code-view').hidden = $('code-close').hidden = !name; };
$('files').addEventListener('click', async e => {
  const name = e.target.closest('button')?.dataset.v; if (!name) return; pick(name); const v = $('code-view'); v.textContent = '讀取中…'; let s;
  try { const r = await fetch('files/' + name); if (!r.ok) throw 0; s = await r.text(); } catch { s = '讀不到檔案，請改用上面的下載連結。'; }
  if (viewing === name) { v.textContent = s; v.scrollTop = v.scrollLeft = 0; }
});
$('code-close').addEventListener('click', () => pick(''));
document.addEventListener('visibilitychange', () => { if (!document.hidden && page === 'mine' && token) refresh().catch(() => {}); });
addEventListener('hashchange', show); show();
