/* 3D-Vorschau eines umgewandelten Charakters (.ps2c, Aufbau siehe tools/ps2/jun_export.py), WebGL ohne Bibliotheken.
   const m = parsePs2c(arrayBuffer);  const v = new Viewer(canvas);  v.show(m);
   v.play(name) Bewegung, v.expr = null (Original-Mimik der Bewegung) oder {joy_mouth: 0.4, …} */
function parsePs2c(buf){
  const D = new DataView(buf), U8 = new Uint8Array(buf);
  let p = 8;
  if (String.fromCharCode(...U8.subarray(0, 4)) !== 'PS2C') throw new Error('Keine .ps2c-Datei');
  const u = () => { const v = D.getUint32(p, true); p += 4; return v; };
  const i = () => { const v = D.getInt32(p, true); p += 4; return v; };
  const f = () => { const v = D.getFloat32(p, true); p += 4; return v; };
  const F = n => { const a = new Float32Array(buf.slice(p, p + 4 * n)); p += 4 * n; return a; };
  const s = n => { let r = ''; for (let k = 0; k < n && U8[p + k]; k++) r += String.fromCharCode(U8[p + k]); p += n; return r; };
  const tag = t => { const ok = p + 4 <= buf.byteLength && String.fromCharCode(...U8.subarray(p, p + 4)) === t; if (ok) p += 4; return ok; };
  const nb = u(), nv = u(), ne = u(), nt = u(), ntex = u(), nmat = u(), nan = u(), m = {};
  m.bones = Array.from({length: nb}, () => ({name: s(24), parent: i(), attach: i(), animated: i(), bt: F(3), m: F(16)}));
  m.mats = Array.from({length: nmat}, () => ({tex: i(), cut: i(), col: F(3)}));
  m.texs = Array.from({length: ntex}, () => { const w = u(), h = u(), px = U8.subarray(p, p + w * h * 4); p += w * h * 4; return {w, h, px}; });
  m.nv = nv; m.first = new Uint32Array(nv); m.count = new Uint32Array(nv); m.uv = new Float32Array(2 * nv);
  for (let k = 0; k < nv; k++) { m.first[k] = u(); m.count[k] = u(); m.uv[2 * k] = f(); m.uv[2 * k + 1] = f(); }
  m.ne = ne; m.eb = new Uint32Array(ne); m.ed = new Float32Array(7 * ne);
  for (let k = 0; k < ne; k++) { m.eb[k] = u(); for (let j = 0; j < 7; j++) m.ed[7 * k + j] = f(); }
  const by = m.mats.map(() => []);
  for (let k = 0; k < nt; k++) { const a = u(), b = u(), c = u(), t = u(); if (by[t]) by[t].push(a, b, c); }
  m.groups = []; let idx = [];
  by.forEach((l, k) => { if (l.length) { m.groups.push({mat: k, from: idx.length, n: l.length}); idx = idx.concat(l); } });
  m.idx = new Uint16Array(idx); m.nt = nt;
  m.anims = Array.from({length: nan}, () => {
    const a = {name: s(32), dur: f(), tracks: new Map(), mor: []};
    for (let k = u(); k > 0; k--) { const b = u(), nr = u(), rot = F(5 * nr), np = u(), pos = F(4 * np); a.tracks.set(b, {rot, nr, pos, np}); }
    return a;
  });
  const extra = u(); p += 56 * extra;
  m.faces = {};
  if (tag('MRPH')) for (let k = u(); k > 0; k--) {
    const n = s(16), c = u(), e = new Uint32Array(c), d = new Float32Array(3 * c);
    for (let j = 0; j < c; j++) { e[j] = u(); d[3 * j] = f(); d[3 * j + 1] = f(); d[3 * j + 2] = f(); }
    m.faces[n] = {e, d};
  }
  if (tag('MORA')) { const n = u(); for (let k = 0; k < n; k++) { const c = u(); for (let j = 0; j < c; j++) { const nm = s(16), nk = u(), keys = F(2 * nk); if (m.anims[k]) m.anims[k].mor.push({name: nm, keys, n: nk}); } } }
  return m;
}

const M4 = {
  mul(a, b, o){ for (let r = 0; r < 16; r += 4) for (let c = 0; c < 4; c++) o[r + c] = a[r] * b[c] + a[r + 1] * b[4 + c] + a[r + 2] * b[8 + c] + a[r + 3] * b[12 + c]; return o; },
  quat(x, y, z, w, t, o){
    const n = Math.hypot(x, y, z, w) || 1; x /= n; y /= n; z /= n; w /= n;
    o[0] = 1 - 2 * (y * y + z * z); o[1] = 2 * (x * y + z * w); o[2] = 2 * (x * z - y * w); o[3] = 0;
    o[4] = 2 * (x * y - z * w); o[5] = 1 - 2 * (x * x + z * z); o[6] = 2 * (y * z + x * w); o[7] = 0;
    o[8] = 2 * (x * z + y * w); o[9] = 2 * (y * z - x * w); o[10] = 1 - 2 * (x * x + y * y); o[11] = 0;
    o[12] = t[0]; o[13] = t[1]; o[14] = t[2]; o[15] = 1; return o; }
};

class Viewer {
  constructor(canvas, still){
    this.cv = canvas; this.still = still; this.m = null; this.expr = null; this.anim = null; this.t = 0; this.playing = true;
    this.view = {yaw: 0, pitch: 4, y: -.78, half: 1.02};
    const gl = this.gl = canvas.getContext('webgl', {alpha: true, antialias: true, premultipliedAlpha: false, preserveDrawingBuffer: !!still});
    if (!gl) throw new Error('Die 3D-Vorschau braucht WebGL.');
    const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(x)); return x; };
    const pr = this.pr = gl.createProgram();
    gl.attachShader(pr, sh(gl.VERTEX_SHADER, `attribute vec3 P; attribute vec3 N; attribute vec2 T; uniform mat3 R; uniform vec3 C; uniform vec2 K; varying vec2 t; varying float l;
      void main(){ vec3 q = R * (P - C), n = normalize(R * N); l = min(1.12, .64 + .5 * max(0., dot(n, normalize(vec3(.35, -.55, .75))))); t = T; gl_Position = vec4(q.x * K.x, -q.y * K.y, -q.z * .2, 1.); }`));
    gl.attachShader(pr, sh(gl.FRAGMENT_SHADER, `precision mediump float; uniform sampler2D S; uniform vec4 A; uniform float cut; varying vec2 t; varying float l;
      void main(){ vec4 c = A.a > .5 ? vec4(A.rgb, 1.) : texture2D(S, t); if (cut > .5 && c.a < .5) discard; gl_FragColor = vec4(min(c.rgb * l, 1.), 1.); }`));
    gl.linkProgram(pr); gl.useProgram(pr);
    this.u = {}; for (const n of ['R', 'C', 'K', 'S', 'A', 'cut']) this.u[n] = gl.getUniformLocation(pr, n);
    this.a = ['P', 'N', 'T'].map(n => gl.getAttribLocation(pr, n)); this.a.forEach(x => gl.enableVertexAttribArray(x));
    this.vb = [gl.createBuffer(), gl.createBuffer(), gl.createBuffer()]; this.ib = gl.createBuffer(); this.tx = [];
    gl.enable(gl.DEPTH_TEST);
    if (!still) { this.input(); const loop = now => { this.frame(now); requestAnimationFrame(loop); }; requestAnimationFrame(loop); }
  }
  show(m){
    const gl = this.gl, keep = this.anim && this.anim.name;
    this.m = m; this.W = m.bones.map(() => new Float32Array(16)); this.pos = new Float32Array(3 * m.nv); this.nor = new Float32Array(3 * m.nv);
    this.off = new Float32Array(3 * m.ne); this.fw = {};
    this.tx.forEach(t => gl.deleteTexture(t));
    this.tx = m.texs.map(t => {
      const x = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, x);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, t.w, t.h, 0, gl.RGBA, gl.UNSIGNED_BYTE, t.px);
      gl.generateMipmap(gl.TEXTURE_2D);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      return x;
    });
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vb[2]); gl.bufferData(gl.ARRAY_BUFFER, m.uv, gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.ib); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, m.idx, gl.STATIC_DRAW);
    this.pose(null, 0); let lo = 9, hi = -9; const hd = m.bones.findIndex(b => b.name === 'Bip01Head');
    this.skin({}); for (let k = 1; k < this.pos.length; k += 3) { lo = Math.min(lo, this.pos[k]); hi = Math.max(hi, this.pos[k]); }
    this.top = lo; this.floor = hi; this.head = hd;
    if (keep) this.play(keep, true);
  }
  play(name, keepTime){ const a = this.m && this.m.anims.find(x => x.name === name) || null; if (a !== this.anim && !keepTime) this.t = 0; this.anim = a; }
  look(face){ const m = this.m; if (!m) return; const h = this.floor - this.top; this.face = face; Object.assign(this.view, face ? {half: .27} : {y: (this.floor + this.top) / 2, half: h * .6}); }
  pose(a, t){
    const m = this.m, L = this.L || (this.L = new Float32Array(16)), W = this.W;
    const key = (k, n, st) => { if (n < 2 || t <= k[0]) return [0, 0]; for (let j = 1; j < n; j++) if (t <= k[j * st]) { const a = k[(j - 1) * st], b = k[j * st]; return [j - 1, b > a ? (t - a) / (b - a) : 0]; } return [n - 1, 0]; };
    m.bones.forEach((b, i) => {
      if (!b.animated) return;
      let l = b.m; const tr = a && a.tracks.get(i);
      if (tr && tr.nr) {
        const [k, f] = key(tr.rot, tr.nr, 5), r = tr.rot; let q = [r[5 * k + 1], r[5 * k + 2], r[5 * k + 3], r[5 * k + 4]], ps = b.bt;
        if (f > 0) { const o = 5 * (k + 1) + 1, d = q[0] * r[o] + q[1] * r[o + 1] + q[2] * r[o + 2] + q[3] * r[o + 3], sg = d < 0 ? -1 : 1, th = Math.acos(Math.min(1, Math.abs(d)));
          let ka = 1 - f, kb = f; if (th > .03) { const sn = Math.sin(th); ka = Math.sin(ka * th) / sn; kb = Math.sin(f * th) / sn; }
          q = q.map((x, j) => ka * x + kb * sg * r[o + j]); }
        if (tr.np) { const [n, g] = key(tr.pos, tr.np, 4), c = tr.pos, e = Math.min(n + 1, tr.np - 1); ps = [1, 2, 3].map(j => c[4 * n + j] + (c[4 * e + j] - c[4 * n + j]) * g); }
        l = M4.quat(q[0], q[1], q[2], q[3], ps, L);
      }
      if (b.parent >= 0) M4.mul(l, W[b.parent], W[i]); else W[i].set(l);
    });
    m.bones.forEach((b, i) => { if (!b.animated) { if (b.attach >= 0) M4.mul(b.m, W[b.attach], W[i]); else W[i].set(b.m); } });
  }
  weights(a, t){   // Original: die Mimikspur der Bewegung
    const r = {}; if (!a) return r;
    for (const x of a.mor) { const k = x.keys; let v = k[2 * x.n - 1]; if (t <= k[0] || x.n < 2) v = k[1]; else for (let j = 1; j < x.n; j++) if (t <= k[2 * j]) { const p = k[2 * j - 2], q = k[2 * j]; v = q > p ? k[2 * j - 1] + (k[2 * j + 1] - k[2 * j - 1]) * (t - p) / (q - p) : k[2 * j + 1]; break; } r[x.name] = v; }
    return r;
  }
  skin(w){
    const m = this.m, P = this.pos, N = this.nor, E = m.ed, off = this.off, W = this.W;
    off.fill(0);
    for (const n in w) { const f = m.faces[n], x = w[n]; if (!f || !x) continue; for (let j = 0; j < f.e.length; j++) { const o = 3 * f.e[j]; off[o] += x * f.d[3 * j]; off[o + 1] += x * f.d[3 * j + 1]; off[o + 2] += x * f.d[3 * j + 2]; } }
    for (let v = 0; v < m.nv; v++) {
      let a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
      for (let k = m.first[v], z = k + m.count[v]; k < z; k++) {
        const g = W[m.eb[k]], o = 7 * k, x = E[o] + off[3 * k], y = E[o + 1] + off[3 * k + 1], q = E[o + 2] + off[3 * k + 2], u = E[o + 3], nx = E[o + 4], ny = E[o + 5], nz = E[o + 6];
        a += x * g[0] + y * g[4] + q * g[8] + u * g[12]; b += x * g[1] + y * g[5] + q * g[9] + u * g[13]; c += x * g[2] + y * g[6] + q * g[10] + u * g[14];
        d += u * (nx * g[0] + ny * g[4] + nz * g[8]); e += u * (nx * g[1] + ny * g[5] + nz * g[9]); f += u * (nx * g[2] + ny * g[6] + nz * g[10]);
      }
      const o = 3 * v; P[o] = a; P[o + 1] = b; P[o + 2] = c; N[o] = d; N[o + 1] = e; N[o + 2] = f;
    }
  }
  frame(now){
    const dt = Math.min(.1, (now - (this.last || now)) / 1000); this.last = now;
    if (!this.m || !this.cv.clientWidth) return;
    if (this.playing) this.t += dt;
    const a = this.anim, hold = .7, cyc = a ? a.dur + (a.name.startsWith('mo_') ? 0 : hold) : 1, t = a && a.dur > .05 ? Math.min(a.dur, this.t % cyc) : 0;
    // Mimik: weich ueberblenden, Blinzeln laeuft immer mit
    const w = this.expr ? Object.assign({}, this.expr) : this.weights(a, t);
    if (this.expr && 'blink_eye' in this.m.faces) { const b = (this.t + 1.2) % 3.4; if (b < .16) w.blink_eye = 1; }
    for (const n in this.m.faces) { const g = w[n] || 0, c = this.fw[n] || 0; this.fw[n] = n === 'blink_eye' ? g : c + (g - c) * Math.min(1, dt * 14); }
    this.pose(a, t); this.skin(this.fw); this.draw();
    if (this.onframe) this.onframe(a ? t / (a.dur || 1) : 0);
  }
  draw(){
    const gl = this.gl, m = this.m, cv = this.cv, V = this.view, r = Math.PI / 180, dpr = this.still ? 1 : window.devicePixelRatio || 1;
    const w = this.still ? cv.width : Math.round(cv.clientWidth * dpr), h = this.still ? cv.height : Math.round(cv.clientHeight * dpr);
    if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; }
    gl.viewport(0, 0, w, h); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    const cy = Math.cos(V.yaw * r), sy = Math.sin(V.yaw * r), cp = Math.cos(V.pitch * r), sp = Math.sin(V.pitch * r);
    // x' = x cy + z sy, z1 = -x sy + z cy, y' = y cp - z1 sp, z' = y sp + z1 cp (spaltenweise)
    gl.uniformMatrix3fv(this.u.R, false, [cy, sy * sp, -sy * cp, 0, cp, sp, sy, -cy * sp, cy * cp]);
    let c = [0, V.y, 0]; if (this.face && this.head >= 0) { const g = this.W[this.head]; c = [g[12], g[13] - .1, g[14]]; }
    gl.uniform3f(this.u.C, c[0], c[1], c[2]); const hf = V.half * Math.max(1, .66 * h / w); gl.uniform2f(this.u.K, h / w / hf, 1 / hf);   // schmale Flaeche: weiter weg
    [this.pos, this.nor].forEach((d, k) => { gl.bindBuffer(gl.ARRAY_BUFFER, this.vb[k]); gl.bufferData(gl.ARRAY_BUFFER, d, gl.DYNAMIC_DRAW); gl.vertexAttribPointer(this.a[k], 3, gl.FLOAT, false, 0, 0); });
    gl.bindBuffer(gl.ARRAY_BUFFER, this.vb[2]); gl.vertexAttribPointer(this.a[2], 2, gl.FLOAT, false, 0, 0);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, this.ib);
    for (const g of m.groups) { const k = m.mats[g.mat], t = this.tx[k.tex]; if (t) gl.bindTexture(gl.TEXTURE_2D, t); gl.uniform4f(this.u.A, k.col[0], k.col[1], k.col[2], t ? 0 : 1); gl.uniform1f(this.u.cut, k.cut); gl.drawElements(gl.TRIANGLES, g.n, gl.UNSIGNED_SHORT, 2 * g.from); }
  }
  still_(m, anim, f, face){ this.show(m); this.anim = m.anims.find(a => a.name === anim) || null; this.look(face); this.pose(this.anim, this.anim ? this.anim.dur * f : 0); this.skin({}); this.draw(); return this.cv.toDataURL(); }
  input(){
    const c = this.cv; let d = null;
    c.addEventListener('pointerdown', e => { d = [e.clientX, e.clientY]; c.setPointerCapture(e.pointerId); });
    c.addEventListener('pointermove', e => { if (!d) return; this.view.yaw += (e.clientX - d[0]) * .5; this.view.pitch = Math.max(-60, Math.min(60, this.view.pitch - (e.clientY - d[1]) * .3)); d = [e.clientX, e.clientY]; });
    c.addEventListener('pointerup', () => d = null); c.addEventListener('pointercancel', () => d = null);
    c.addEventListener('wheel', e => { e.preventDefault(); this.view.half = Math.max(.12, Math.min(1.8, this.view.half * Math.exp(e.deltaY * .001))); }, {passive: false});
    c.addEventListener('dblclick', () => { this.view.yaw = 0; this.view.pitch = 4; this.look(this.face); });
  }
}
