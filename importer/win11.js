/* =====================================================================
   Windows-11-Bausteine (JS) fuer die WebView2-Huelle. Im <head> laden (vor dem Body),
   damit winApplyHost die Titelleiste setzt, bevor etwas gezeichnet wird.
   Alles haengt an window.W:  W.toast, W.dlg, W.CM, W.Search, W.Jump, W.back, W.hostPost
   ===================================================================== */

/* ---------- Bruecke zur Huelle (App.cs): Akzentfarbe, Titelleiste, aktiv/inaktiv ---------- */
function winApplyHost(h){
  window.winHost = Object.assign(window.winHost || {}, h || {});
  const r = document.documentElement, x = window.winHost;
  if (!x.native) return;
  r.classList.add('native');
  if (x.accentLight && !window.winAccentLock) r.style.setProperty('--accent-l', x.accentLight);
  if (x.accentDark && !window.winAccentLock) r.style.setProperty('--accent-d', x.accentDark);
  if (x.caption && x.caption.h) {              // Werte kommen in echten Pixeln -> durch devicePixelRatio teilen
    const dpr = window.devicePixelRatio || 1;
    r.classList.add('frame');
    r.style.setProperty('--tb-h', Math.max(48, Math.round(x.caption.h / dpr)) + 'px');
    r.style.setProperty('--tb-r', Math.ceil(x.caption.w / dpr) + 'px');
    r.style.setProperty('--tb-inset', Math.round((x.caption.inset || 0) / dpr) + 'px');
  }
  if ('active' in x) r.classList.toggle('inactive', !x.active);
}
winApplyHost();
window.addEventListener('resize', () => winApplyHost());

window.W = (() => {
  const $ = (s, el) => (el || document).querySelector(s);
  const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  const isNative = () => document.documentElement.classList.contains('native');
  // Befehle an die Huelle: {cmd:'theme', value:'system'|'light'|'dark'}, {cmd:'openFolder'}
  function hostPost(o){ try { window.chrome.webview.postMessage(JSON.stringify(o)); return true; } catch(e){ return false; } }

  /* ---------- Meldung unten (InfoBar/Toast), optional mit Aktion "Rueckgaengig" ---------- */
  let toastT;
  function toast(msg, err, action){
    let t = $('.toast'); if (t) t.remove();
    t = document.createElement('div'); t.className = 'toast' + (err ? ' err' : ''); t.setAttribute('role', err ? 'alert' : 'status');
    t.innerHTML = `<span class="ico" aria-hidden="true">${err ? '&#xEA39;' : action ? '&#xE73E;' : '&#xE946;'}</span><span class="msg">${esc(msg)}</span>`;
    if (action) { const b = document.createElement('button'); b.className = 'btn small'; b.type = 'button'; b.textContent = action.label; b.onclick = () => { t.remove(); action.fn(); }; t.appendChild(b); }
    const x = document.createElement('button'); x.className = 'btn small subtle'; x.type = 'button'; x.setAttribute('aria-label', 'Schließen'); x.innerHTML = '<span class="ico" aria-hidden="true">&#xE711;</span>'; x.onclick = () => t.remove(); t.appendChild(x);
    document.body.appendChild(t);
    clearTimeout(toastT); toastT = setTimeout(() => t.remove(), err ? 8000 : action ? 7000 : 3500);
  }

  /* ---------- Dialog (ersetzt confirm/prompt). dlg({title,text,ok,cancel,input,danger}) -> Promise ---------- */
  function dlg(o){
    return new Promise(resolve => {
      const prev = document.activeElement;
      const s = document.createElement('div'); s.className = 'cd-smoke';
      s.innerHTML = `<div class="cd" role="dialog" aria-modal="true" aria-labelledby="cdT"><div class="cd-body"><h3 id="cdT">${esc(o.title || document.title)}</h3>${o.text ? `<p>${esc(o.text)}</p>` : ''}${o.input != null ? `<input class="fld" id="cdIn" value="${esc(o.input)}" autocomplete="off">` : ''}</div>
        <div class="cd-foot"><button class="btn primary" type="button" data-r="ok">${esc(o.ok || 'OK')}</button>${o.cancel === false ? '' : `<button class="btn" type="button" data-r="cancel">${esc(o.cancel || 'Abbrechen')}</button>`}</div></div>`;
      document.body.appendChild(s);
      const inp = s.querySelector('#cdIn');
      const done = ok => { s.remove(); document.removeEventListener('keydown', key, true); if (prev && prev.focus) prev.focus(); resolve(o.input != null ? (ok ? inp.value.trim() : null) : ok); };
      const key = e => {
        if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); done(false); }
        else if (e.key === 'Enter' && !e.target.matches('button')) { e.preventDefault(); e.stopPropagation(); done(true); }
        else if (e.key === 'Tab') { const f = [...s.querySelectorAll('input,button')]; const i = f.indexOf(document.activeElement); if (e.shiftKey ? i <= 0 : i === f.length - 1) { e.preventDefault(); f[e.shiftKey ? f.length - 1 : 0].focus(); } }
        else if (!s.contains(e.target)) e.stopPropagation();
      };
      document.addEventListener('keydown', key, true);
      s.addEventListener('click', e => { const b = e.target.closest('[data-r]'); if (b) done(b.dataset.r === 'ok'); });
      setTimeout(() => { if (inp) { inp.focus(); inp.select(); } else s.querySelector(o.danger ? '[data-r="cancel"]' : '[data-r="ok"]').focus(); }, 0);
    });
  }

  /* ---------- Milchglas: weichgezeichnete Kopie des Fensters (.app) in ein Flyout legen ----------
     backdrop-filter wirkt im transparenten WebView2 (Mica) nicht. Deshalb Kopie + blur + Toenung.
     Farben scheinen durch, Text nicht. Scrollpositionen werden uebernommen. */
  function glass(m){
    if (!isNative()) return;
    try {
      const app = $('.app'); if (!app) return;
      const r = m.getBoundingClientRect();
      const g = document.createElement('div'); g.className = 'glass'; g.setAttribute('aria-hidden', 'true'); g.inert = true;
      const c = app.cloneNode(true);
      const orig = [...app.querySelectorAll('*')], copy = [...c.querySelectorAll('*')];
      g.appendChild(c);
      const bw = parseFloat(getComputedStyle(m).borderLeftWidth) || 0;
      Object.assign(g.style, {left: (-r.left - bw) + 'px', top: (-r.top - bw) + 'px', width: innerWidth + 'px', height: innerHeight + 'px'});
      const t = document.createElement('div'); t.className = 'glass-tint';
      m.prepend(t); m.prepend(g); m.classList.add('glassy');
      orig.forEach((o, i) => { if ((o.scrollTop || o.scrollLeft) && copy[i]) { copy[i].scrollTop = o.scrollTop; copy[i].scrollLeft = o.scrollLeft; } });
      c.querySelectorAll('[id]').forEach(e => e.removeAttribute('id'));
      c.querySelectorAll('img[loading]').forEach(i => i.removeAttribute('loading'));
      c.querySelectorAll('.sug, .jump-grid, .ctx').forEach(e => e.remove());
    } catch(e){}
  }

  /* ---------- Kontextmenue ----------
     W.CM.open(items, x, y)  items: [{label, icon:'&#xE8C8;', key:'Strg+C', act, disabled, danger, selected, checked, sub:[...]},
                                     '-', {header:'Text'}, {bar:[{label, icon, act, danger}]}]  */
  const CM = {
    stack: [], kbd: false,
    open(items, x, y, anchor){
      this.close();
      const m = this.build(items, 0);
      this.place(m, x, y, anchor);
      glass(m);
      document.addEventListener('keydown', this.onKey, true);
      setTimeout(() => { const b = m.querySelector(':scope > .mi:not(:disabled), :scope > .ctx-bar > .mi:not(:disabled)'); if (b && this.kbd) b.focus(); }, 0);
    },
    // Menue unter einem Knopf (z. B. Auswahlmenue "Sortieren nach")
    openAt(btn, items){ const r = btn.getBoundingClientRect(); this.kbd = false; this.open(items, r.left, r.bottom + 4, null); },
    build(items, level){
      const m = document.createElement('div'); m.className = 'ctx'; m.setAttribute('role', 'menu');
      const list = items.filter(Boolean).filter((it, i, a) => it !== '-' || (i > 0 && a[i - 1] !== '-' && i < a.length - 1));
      while (list[list.length - 1] === '-') list.pop();
      while (list[0] === '-') list.shift();
      list.forEach(it => {
        if (it === '-') { m.appendChild(document.createElement('hr')); return; }
        if (it.header) { const h = document.createElement('div'); h.className = 'hdr'; h.textContent = it.header; m.appendChild(h); return; }
        if (it.bar) {
          const bar = document.createElement('div'); bar.className = 'ctx-bar';
          it.bar.filter(Boolean).forEach(bi => {
            const b = document.createElement('button'); b.type = 'button'; b.className = 'mi' + (bi.danger ? ' danger' : ''); b.setAttribute('role', 'menuitem'); b.title = bi.title || bi.label;
            b.innerHTML = `<span class="ico" aria-hidden="true">${bi.icon}</span><span class="lbl">${esc(bi.label)}</span>`;
            b.addEventListener('mouseenter', () => this.closeFrom(level + 1));
            b.addEventListener('click', e => { e.stopPropagation(); this.close(); if (bi.act) setTimeout(bi.act, 0); });
            bar.appendChild(b);
          });
          m.appendChild(bar);
          return;
        }
        const b = document.createElement('button'); b.type = 'button'; b.className = 'mi'; b.setAttribute('role', 'menuitem');
        if (it.sub) b.classList.add('sub'); if (it.danger) b.classList.add('danger'); if (it.disabled) b.disabled = true;
        if (it.selected) { b.classList.add('selected'); b.setAttribute('aria-checked', 'true'); }
        b.innerHTML = `<span class="ico" aria-hidden="true">${it.checked ? '&#xE73E;' : (it.icon || '')}</span><span class="lbl">${esc(it.label)}</span>${it.key ? `<span class="k">${esc(it.key)}</span>` : ''}`;
        b.addEventListener('mouseenter', () => { this.closeFrom(level + 1); m.querySelectorAll('.mi.hot').forEach(x => x.classList.remove('hot')); if (it.sub && !it.disabled) this.openSub(b, it.sub, level + 1); });
        b.addEventListener('click', e => { e.stopPropagation(); if (it.sub) { this.openSub(b, it.sub, level + 1, true); return; } this.close(); if (it.act) setTimeout(it.act, 0); });
        b._item = it;
        m.appendChild(b);
      });
      if (!list.some(it => it && (it.icon || it.checked))) m.classList.add('noicons');
      m.addEventListener('contextmenu', e => e.preventDefault());
      document.body.appendChild(m);
      this.stack[level] = m;
      return m;
    },
    openSub(btn, items, level, focus){
      this.closeFrom(level);
      btn.classList.add('hot');
      const m = this.build(items, level), r = btn.getBoundingClientRect();
      this.place(m, r.right - 2, r.top - 5, null, r.left + 2);
      glass(m);
      if (focus || this.kbd) { const b = m.querySelector(':scope > .mi:not(:disabled)'); if (b) b.focus(); }
    },
    place(m, x, y, anchor, flipX){
      const w = m.offsetWidth, h = m.offsetHeight, Wd = innerWidth, Ht = innerHeight;
      if (anchor) { x = anchor.left; y = anchor.top - h - 4 < 8 ? anchor.bottom + 4 : anchor.top - h - 4; }
      if (x + w > Wd - 8) x = flipX != null ? flipX - w : Wd - w - 8;
      if (y + h > Ht - 8) y = Math.max(8, Ht - h - 8);
      m.style.left = Math.max(8, x) + 'px'; m.style.top = Math.max(8, y) + 'px';
    },
    closeFrom(level){ while (this.stack.length > level) { const m = this.stack.pop(); if (m) m.remove(); } },
    close(){ this.closeFrom(0); document.removeEventListener('keydown', CM.onKey, true); },
    get isOpen(){ return this.stack.length > 0; },
    onKey(e){
      const lvl = CM.stack.length - 1, m = CM.stack[lvl]; if (!m) return;
      const cur = document.activeElement && m.contains(document.activeElement) ? document.activeElement : null;
      const btns = [...m.querySelectorAll(':scope > .mi:not(:disabled), :scope > .ctx-bar > .mi:not(:disabled)')];
      const i = btns.indexOf(cur);
      if (e.key === 'ArrowDown' || e.key === 'ArrowUp') { e.preventDefault(); e.stopPropagation(); const n = e.key === 'ArrowDown' ? (i + 1) % btns.length : (i <= 0 ? btns.length - 1 : i - 1); if (btns[n]) btns[n].focus(); }
      else if (e.key === 'ArrowRight' && cur && cur._item && cur._item.sub) { e.preventDefault(); e.stopPropagation(); CM.kbd = true; CM.openSub(cur, cur._item.sub, lvl + 1, true); }
      else if (e.key === 'ArrowLeft' && lvl > 0) { e.preventDefault(); e.stopPropagation(); CM.closeFrom(lvl); const hot = CM.stack[lvl - 1].querySelector('.mi.hot'); if (hot) { hot.classList.remove('hot'); hot.focus(); } }
      else if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); if (lvl > 0) { CM.closeFrom(lvl); const hot = CM.stack[lvl - 1].querySelector('.mi.hot'); if (hot) hot.focus(); } else CM.close(); }
      else if (e.key === 'Enter' || e.key === ' ') { if (cur) { e.preventDefault(); e.stopPropagation(); CM.kbd = true; cur.click(); } }
      else if (e.key === 'Tab') { e.preventDefault(); e.stopPropagation(); }
    },
  };
  document.addEventListener('mousedown', e => { if (CM.isOpen && !e.target.closest('.ctx')) CM.close(); }, true);
  window.addEventListener('blur', () => CM.close());
  window.addEventListener('resize', () => CM.close());
  // Scrollen schliesst das Menue - aber NICHT das Scrollen der Glas-Kopie im Menue selbst (sonst geht es sofort wieder zu)
  document.addEventListener('scroll', e => { if (e.target && e.target.closest && e.target.closest('.ctx, .sug')) return; CM.close(); }, true);
  // Umschalt+F10 / Kontextmenue-Taste merken: dann erster Eintrag fokussiert
  document.addEventListener('keydown', e => { if (e.key === 'ContextMenu' || (e.shiftKey && e.key === 'F10')) CM.kbd = true; }, true);
  document.addEventListener('mousedown', () => { CM.kbd = false; }, true);

  /* ---------- Suchfeld mit Vorschlaegen, Autovervollstaendigung (Pfeil rechts) und X ----------
     W.Search({input, provider, onInput, max})
       provider(q) -> [{title, sub, icon:'&#xE8B2;' | img:'url', act}]  (bestes zuerst)
       onInput(q)  -> z. B. die Liste daneben live filtern  */
  function Search(o){
    const inp = o.input, box = inp.closest('.search'), sbox = inp.closest('.sbox');
    const sug = box.querySelector('.sug'), ghost = sbox.querySelector('.ghost'), clear = sbox.querySelector('.sx');
    const MAX = o.max || 8;
    const S = { res: [], hot: -1, ghost: '', gT: 0 };
    const mark = (t, q) => { const s = String(t || ''), i = s.toLowerCase().indexOf(q.trim().toLowerCase()); if (i < 0 || !q.trim()) return esc(s); const n = q.trim().length; return esc(s.slice(0, i)) + '<b>' + esc(s.slice(i, i + n)) + '</b>' + esc(s.slice(i + n)); };
    const syncX = () => { if (clear) clear.hidden = !inp.value; };
    function show(){
      const q = inp.value;
      if (!q.trim() || document.activeElement !== inp) { hide(); return; }
      const all = o.provider(q) || []; S.res = all.slice(0, MAX); S.hot = -1;
      sug.innerHTML = '<div class="sug-in">' + (S.res.length
        ? S.res.map((r, i) => `<button type="button" class="sug-i" role="option" id="sug${i}" data-sug="${i}" tabindex="-1">${r.img ? `<span class="sug-cv"><img alt="" src="${esc(r.img)}"></span>` : `<span class="sug-cv" aria-hidden="true">${r.icon || '&#xE8A5;'}</span>`}<span class="sug-tx"><span class="sug-t">${mark(r.title, q)}</span>${r.sub ? `<span class="sug-s">${esc(r.sub)}</span>` : ''}</span><span class="sug-go" aria-hidden="true">&#xE76C;</span></button>`).join('')
          + (all.length > MAX ? `<div class="sug-foot">${all.length} Treffer – Eingabe öffnet den ersten</div>` : '')
        : `<div class="sug-none">Keine Ergebnisse für „${esc(q.trim())}“</div>`) + '</div>';
      sug.classList.remove('glassy'); sug.hidden = false; inp.setAttribute('aria-expanded', 'true');
      cancelAnimationFrame(S.gT); S.gT = requestAnimationFrame(() => { if (!sug.hidden && !sug.querySelector(':scope > .glass')) glass(sug); });
    }
    function hide(){ S.ghost = ''; if (ghost) ghost.innerHTML = ''; if (sug.hidden) return; sug.hidden = true; sug.innerHTML = ''; S.res = []; S.hot = -1; inp.setAttribute('aria-expanded', 'false'); inp.removeAttribute('aria-activedescendant'); }
    function setHot(i){
      S.hot = i;
      sug.querySelectorAll('.sug-i').forEach((b, k) => { b.classList.toggle('hot', k === i); b.setAttribute('aria-selected', String(k === i)); });
      const b = sug.querySelector('#sug' + i); if (b) { b.scrollIntoView({block: 'nearest'}); inp.setAttribute('aria-activedescendant', b.id); }
    }
    // grauer Rest des ersten Treffers, dessen Titel mit dem Getippten beginnt
    function updateGhost(allow){
      const v = inp.value; S.ghost = '';
      if (allow && v.trim() && document.activeElement === inp && inp.selectionStart === v.length && inp.selectionEnd === v.length && inp.scrollWidth <= inp.clientWidth) {
        const lv = v.toLowerCase();
        S.ghost = S.res.map(r => r.title || '').find(t => t.length > v.length && t.toLowerCase().startsWith(lv)) || '';
      }
      if (ghost) ghost.innerHTML = S.ghost ? `<span class="gt">${esc(v)}</span>${esc(S.ghost.slice(v.length))}` : '';
    }
    function choose(r){ hide(); inp.blur(); if (r && r.act) r.act(); }
    function changed(){ syncX(); if (o.onInput) o.onInput(inp.value); }
    inp.addEventListener('input', e => { changed(); show(); updateGhost(!String(e.inputType || '').startsWith('delete')); });
    inp.addEventListener('focus', () => { if (inp.value.trim()) show(); });
    inp.addEventListener('blur', hide);
    inp.addEventListener('mousedown', () => updateGhost(false));
    inp.addEventListener('keydown', e => {
      const atEnd = inp.selectionStart === inp.value.length && inp.selectionEnd === inp.value.length;
      if (e.key === 'ArrowRight' && S.ghost && atEnd) { e.preventDefault(); inp.value = S.ghost; changed(); show(); updateGhost(false); return; }
      if (S.ghost && ['ArrowLeft','ArrowRight','ArrowUp','ArrowDown','Home','End','Backspace','Delete'].includes(e.key)) updateGhost(false);
      const open = !sug.hidden, n = S.res.length;
      if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); if (open) hide(); else if (inp.value) { inp.value = ''; changed(); } return; }
      if (!open) { if (e.key === 'ArrowDown' && inp.value.trim()) { e.preventDefault(); show(); setHot(0); } return; }
      if (e.key === 'ArrowDown' && n) { e.preventDefault(); setHot((S.hot + 1) % n); }
      else if (e.key === 'ArrowUp' && n) { e.preventDefault(); setHot(S.hot <= 0 ? n - 1 : S.hot - 1); }
      else if (e.key === 'Enter') { e.preventDefault(); if (n) choose(S.res[Math.max(0, S.hot)]); }
    });
    sug.addEventListener('mousedown', e => e.preventDefault());       // Klick soll das Feld nicht vorher schliessen
    sug.addEventListener('click', e => { const b = e.target.closest('[data-sug]'); if (b) choose(S.res[+b.dataset.sug]); });
    sug.addEventListener('mousemove', e => { const b = e.target.closest('[data-sug]'); if (b && +b.dataset.sug !== S.hot) setHot(+b.dataset.sug); });
    if (clear) { clear.addEventListener('mousedown', e => e.preventDefault()); clear.addEventListener('click', () => { inp.value = ''; changed(); hide(); inp.focus(); }); }
    syncX();
    return { show, hide, clear(){ inp.value = ''; changed(); hide(); } };
  }

  /* ---------- Buchstaben-Uebersicht (Klick auf Gruppenueberschrift) ----------
     W.Jump.open({area: Element (wo sonst die Liste steht), letters: ['#','A',...], have: Set, cur, onPick(L)})
     Elemente mit Klasse .jump-hide werden solange ausgeblendet. */
  const Jump = {
    open(o){
      this.close(); CM.close();
      const rc = o.area.getBoundingClientRect(), top = Math.max(rc.top, o.top || rc.top);
      const j = document.createElement('div'); j.className = 'jump'; j.id = 'winJump'; j.setAttribute('role', 'dialog'); j.setAttribute('aria-label', 'Zu Buchstabe springen');
      Object.assign(j.style, {left: rc.left + 'px', top: top + 'px', width: rc.width + 'px', height: (rc.bottom - top) + 'px'});
      j.innerHTML = `<div class="jump-grid">${o.letters.map(L => `<button type="button" data-l="${esc(L)}"${o.have.has(L) ? '' : ' disabled'}${L === o.cur ? ' class="cur"' : ''}>${esc(L)}</button>`).join('')}</div>`;
      j.addEventListener('click', e => { const b = e.target.closest('button[data-l]'); this.close(); if (b) o.onPick(b.dataset.l); });
      j.addEventListener('contextmenu', e => e.preventDefault());
      document.body.appendChild(j);
      document.documentElement.classList.add('jumping');
      const f = j.querySelector(`button[data-l="${o.cur}"]:not(:disabled)`) || j.querySelector('button:not(:disabled)'); if (f) f.focus();
      this.key = e => {
        if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); this.close(); return; }
        if (e.key.length === 1 && /[a-z#]/i.test(e.key)) { const b = j.querySelector(`button[data-l="${e.key.toUpperCase()}"]:not(:disabled)`); if (b) { e.preventDefault(); b.click(); } }
      };
      document.addEventListener('keydown', this.key, true);
    },
    close(){ document.documentElement.classList.remove('jumping'); const j = $('#winJump'); if (j) j.remove(); if (this.key) document.removeEventListener('keydown', this.key, true); },
  };

  /* ---------- Zurueck: Pfeil in der Titelleiste, Alt+Links, Maus-Zuruecktaste ----------
     W.back.set(fn | null)  -> Pfeil aktiv/inaktiv */
  const back = {
    fn: null,
    set(fn){ this.fn = fn; const b = $('#tbBack'); if (b) b.disabled = !fn; },
    go(){ if (this.fn) this.fn(); },
  };
  document.addEventListener('click', e => { if (e.target.closest('#tbBack')) back.go(); });
  document.addEventListener('keydown', e => { if (e.altKey && e.key === 'ArrowLeft') { e.preventDefault(); back.go(); } });
  document.addEventListener('mouseup', e => { if (e.button === 3) { e.preventDefault(); back.go(); } });

  return { $, esc, hostPost, toast, dlg, glass, CM, Search, Jump, back };
})();
