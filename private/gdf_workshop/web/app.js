// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools,
// without the author's written consent. See AI-POLICY.md.
"use strict";
const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];
const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
function toast(msg, ms = 1800) {
  const t = $("#toast"); t.textContent = msg; t.classList.add("on");
  clearTimeout(toast.h); toast.h = setTimeout(() => t.classList.remove("on"), ms);
}
async function api(path, opt) {
  const r = await fetch(path, opt);
  if (!r.ok) throw new Error(await r.text());
  return r;
}

// ---------- tabs and status ----------
$$("#tabs button").forEach((b) => b.onclick = () => showTab(b.dataset.tab));
function showTab(name) {
  $$("#tabs button").forEach((b) => b.classList.toggle("on", b.dataset.tab === name));
  $$(".tab").forEach((t) => t.classList.toggle("on", t.id === name));
  if (name === "log") loadLog();
  try { localStorage.setItem("gdfws.tab", name); } catch (e) {}
}
let state = {};
async function refreshState() {
  try {
    state = await (await api("/api/state")).json();
    const p = $("#gamePill");
    p.textContent = state.running ? "Game running · tuning applies live" : (state.game ? "Game closed" : "soh.exe not found");
    p.classList.toggle("run", !!state.running);
    p.title = state.gameDir;
    if (T.loaded && state.tuningMtime && T.mtime && state.tuningMtime !== T.mtime && !T.saving && T.dirty.size === 0) {
      await loadTuning(true); // (changed outside: by hand, or a new release's file)
      toast("Tuning file changed on disk: reloaded");
    }
  } catch (e) { $("#gamePill").textContent = "Workshop offline"; }
}
setInterval(refreshState, 3000);
setInterval(() => fetch("/api/ping").catch(() => {}), 5000);
fetch("/api/ping");
$("#launch").onclick = async () => { try { await api("/api/launch", { method: "POST" }); toast("Starting the game…"); } catch (e) { toast("Couldn't start it: " + e.message, 4000); } };
$("#folder").onclick = () => fetch("/api/folder", { method: "POST" });
$("#quit").onclick = async () => {
  if (T.dirty.size && !confirm("Unsaved tuning changes. Quit anyway?")) return;
  await fetch("/api/quit", { method: "POST" }).catch(() => {});
  document.body.innerHTML = "<div style='margin:20vh auto;text-align:center;font:20px Georgia;color:#c9a24a'>The Workshop is closed. You can close this tab.</div>";
};

// ---------- BOARD ----------
const STATUSES = [
  { id: "fix", name: "Needs work", c: "#c8282d" },
  { id: "check", name: "To test", c: "#e8c66e" },
  { id: "plan", name: "Planned", c: "#5a86b8" },
  { id: "idea", name: "Ideas", c: "#8a5cb8" },
  { id: "done", name: "Works", c: "#5f9a5a" },
  { id: "shelved", name: "Shelved", c: "#6b5d55" },
];
const B = { cards: [], notes: "" };
let editing = null;
async function loadBoard() {
  const d = await (await api("/api/board")).json();
  B.cards = d.cards || []; B.notes = d.notes || "";
  renderBoard();
}
let saveBoardT;
function saveBoard() {
  clearTimeout(saveBoardT);
  $("#bSaved").textContent = "saving…";
  saveBoardT = setTimeout(async () => {
    try { await api("/api/board", { method: "PUT", body: JSON.stringify({ cards: B.cards, notes: B.notes }, null, 1) }); $("#bSaved").textContent = "saved"; }
    catch (e) { $("#bSaved").textContent = "not saved: " + e.message; }
  }, 300);
}
function areas() { return [...new Set(B.cards.map((c) => c.area).filter(Boolean))].sort(); }
function renderBoard() {
  const q = $("#bSearch").value.toLowerCase(), area = $("#bArea").value;
  const sel = $("#bArea"), cur = sel.value;
  sel.innerHTML = '<option value="">All areas</option>' + areas().map((a) => `<option>${esc(a)}</option>`).join("");
  sel.value = cur;
  $("#areaList").innerHTML = areas().map((a) => `<option value="${esc(a)}">`).join("");
  const cols = $("#cols"); cols.innerHTML = "";
  for (const s of STATUSES) {
    const list = B.cards.filter((c) => c.status === s.id && (!area || c.area === area) &&
      (!q || (c.title + " " + c.notes + " " + c.area + " " + c.ver).toLowerCase().includes(q)));
    const col = document.createElement("div"); col.className = "col"; col.dataset.status = s.id;
    col.innerHTML = `<h3><span class="dot" style="background:${s.c}"></span>${s.name}<span class="n">${list.length}</span></h3><div class="cards"></div>`;
    const box = $(".cards", col);
    for (const c of list) {
      const el = document.createElement("div"); el.className = "card"; el.draggable = true; el.style.setProperty("--c", s.c);
      el.innerHTML = `<div class="t">${esc(c.title)}</div><div class="m">${c.area ? `<span>${esc(c.area)}</span>` : ""}${c.ver ? `<span>${esc(c.ver)}</span>` : ""}</div>` +
        (c.notes ? `<div class="nt">${esc(c.notes)}</div>` : "");
      el.ondragstart = (e) => { e.dataTransfer.setData("text/plain", c.id); };
      el.onclick = () => openCard(c);
      box.appendChild(el);
    }
    col.ondragover = (e) => { e.preventDefault(); col.classList.add("over"); };
    col.ondragleave = () => col.classList.remove("over");
    col.ondrop = (e) => {
      e.preventDefault(); col.classList.remove("over");
      const c = B.cards.find((x) => x.id === e.dataTransfer.getData("text/plain"));
      if (c && c.status !== s.id) { c.status = s.id; B.cards.splice(B.cards.indexOf(c), 1); B.cards.unshift(c); renderBoard(); saveBoard(); }
    };
    cols.appendChild(col);
  }
}
$("#bSearch").oninput = renderBoard;
$("#bArea").onchange = renderBoard;
const f = $("#cardForm");
f.status.innerHTML = STATUSES.map((s) => `<option value="${s.id}">${s.name}</option>`).join("");
function openCard(c) {
  editing = c;
  $("#cardHead").textContent = c ? "Edit card" : "New card";
  f.title.value = c ? c.title : ""; f.area.value = c ? c.area : ($("#bArea").value || "");
  f.status.value = c ? c.status : "plan"; f.ver.value = c ? c.ver : ""; f.notes.value = c ? c.notes : "";
  $("#cardDel").style.display = c ? "" : "none";
  $("#cardDlg").showModal();
}
$("#bAdd").onclick = () => openCard(null);
$("#cardDlg").addEventListener("close", () => {
  if ($("#cardDlg").returnValue !== "ok") return;
  const v = { title: f.title.value.trim(), area: f.area.value.trim(), status: f.status.value, ver: f.ver.value.trim(), notes: f.notes.value.trim() };
  if (!v.title) return;
  if (editing) Object.assign(editing, v);
  else B.cards.unshift({ id: "c" + Date.now().toString(36), ...v });
  renderBoard(); saveBoard();
});
$("#cardDel").onclick = () => {
  if (editing && confirm(`Delete "${editing.title}"?`)) {
    B.cards.splice(B.cards.indexOf(editing), 1); $("#cardDlg").close(); renderBoard(); saveBoard();
  }
};
$("#bCopy").onclick = async () => {
  const part = (id, head) => {
    const l = B.cards.filter((c) => c.status === id);
    return l.length ? `${head}\n` + l.map((c) => `- ${c.title}${c.area ? ` (${c.area})` : ""}${c.notes ? `: ${c.notes.replace(/\n+/g, " ")}` : ""}`).join("\n") + "\n" : "";
  };
  const txt = ["From the Workshop board:\n", part("fix", "Needs work:"), part("plan", "Planned (next up):"), part("check", "Still to test:")].filter(Boolean).join("\n");
  try { await navigator.clipboard.writeText(txt); toast("Copied: paste it into the chat"); }
  catch (e) { prompt("Copy this:", txt); }
};

// ---------- TUNING ----------
// The file is edited as text, line by line, so its comments, sections and layout stay as they are.
const LINE = /^(\s*)"([^"]+)"(\s*:\s*)(\[[^\]]*\]|"(?:[^"\\]|\\.)*"|[^,\s/]+)(\s*,?)(\s*)(\/\/.*)?$/;
const T = { lines: [], eol: "\n", keys: [], byKey: {}, defaults: {}, used: {}, dirty: new Set(), loaded: false, mtime: 0, group: "", saving: false, orig: "" };
function stripComments(text) {
  let out = "", inS = false;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (inS) { out += c; if (c === "\\") { out += text[++i] || ""; } else if (c === '"') inS = false; continue; }
    if (c === '"') { inS = true; out += c; continue; }
    if (c === "/" && text[i + 1] === "/") { while (i < text.length && text[i] !== "\n") i++; out += "\n"; continue; }
    if (c === "/" && text[i + 1] === "*") { i = text.indexOf("*/", i + 2); if (i < 0) break; i++; continue; }
    out += c;
  }
  return out;
}
function fmtNum(n) {
  if (!isFinite(n)) return "0";
  if (Number.isInteger(n)) return String(n);
  return String(Math.round(n * 10000) / 10000);
}
function fmtVal(v) {
  if (Array.isArray(v)) return "[" + v.map(fmtNum).join(", ") + "]";
  if (typeof v === "number") return fmtNum(v);
  return JSON.stringify(v);
}
function parseTuning(text) {
  T.eol = text.includes("\r\n") ? "\r\n" : "\n";
  T.lines = text.split(/\r?\n/);
  T.keys = []; T.byKey = {};
  let section = "General";
  T.lines.forEach((l, i) => {
    const sm = l.match(/^\s*\/\/\s*-{2,}\s*(.*?)\s*-{2,}\s*$/);
    if (sm) { section = sm[1]; return; }
    const m = l.match(LINE);
    if (!m) return;
    let v; try { v = JSON.parse(m[4]); } catch (e) { v = m[4]; }
    const e = { key: m[2], line: i, value: v, orig: v, section, comment: m[7] ? m[7].replace(/^\/\/\s?/, "") : "" };
    T.keys.push(e); T.byKey[e.key] = e;
  });
  // a comment-less key takes the note of the line before it when that's a lone comment
  for (const e of T.keys) {
    if (!e.comment && e.line > 0) { const p = T.lines[e.line - 1].match(/^\s*\/\/\s?(.*)$/); if (p && !/^-{2,}/.test(p[1])) e.comment = p[1]; }
  }
}
function setLine(e) {
  const m = T.lines[e.line].match(LINE);
  if (!m) return;
  const oldV = m[4], newV = fmtVal(e.value);
  let gap = m[6];
  if (m[7]) gap = " ".repeat(Math.max(1, gap.length + oldV.length - newV.length));
  T.lines[e.line] = m[1] + '"' + e.key + '"' + m[3] + newV + m[5] + gap + (m[7] || "");
}
function lastKeyLine() { return T.keys.reduce((a, e) => Math.max(a, e.line), -1); }
function addKey(key, value) {
  // a new line after the last key: that one gets its comma
  let at = lastKeyLine();
  if (at < 0) { at = T.lines.findIndex((l) => l.trim() === "{"); }
  else {
    const m = T.lines[at].match(LINE);
    if (m && !m[5].includes(",")) { const rest = m[5] + m[6]; T.lines[at] = m[1] + '"' + m[2] + '"' + m[3] + m[4] + "," + (rest.length > 1 ? rest.slice(1) : (m[7] ? " " : "")) + (m[7] || ""); }
  }
  const d = T.defaults[key];
  const note = "// (added in the Workshop" + (d && d.file ? ", " + d.file : "") + ")";
  T.lines.splice(at + 1, 0, '  "' + key + '": ' + fmtVal(value) + "  " + note);
  parseTuning(T.lines.join(T.eol));
}
function tuningText() { return T.lines.join(T.eol); }
async function loadTuning(keepGroup) {
  try {
    const text = await (await api("/api/tuning")).text();
    T.orig = text; parseTuning(text); T.dirty.clear(); T.loaded = true;
    T.mtime = state.tuningMtime || 0;
  } catch (e) { T.lines = ["{", "}"]; T.keys = []; T.byKey = {}; T.loaded = true; toast("No ganondorf_tuning.json yet: a new one will be made on save", 3500); }
  try { T.used = JSON.parse(await (await api("/api/keys")).text()); } catch (e) { T.used = {}; }
  if (!keepGroup) T.group = "";
  renderGroups(); renderKeys(); updDirty();
}
function groups() {
  const g = new Map();
  for (const e of T.keys) g.set(e.section, (g.get(e.section) || 0) + 1);
  return g;
}
function missingKeys() { return Object.keys(T.defaults).filter((k) => !T.byKey[k]).sort(); }
function renderGroups() {
  const g = groups(), changedIn = new Set([...T.dirty].map((k) => T.byKey[k] && T.byKey[k].section));
  const miss = missingKeys().length;
  let h = `<a data-g="" class="${T.group === "" ? "on" : ""}">Everything<span class="n">${T.keys.length}</span></a>`;
  for (const [name, n] of g) h += `<a data-g="${esc(name)}" class="${T.group === name ? "on" : ""}">${esc(name)}${changedIn.has(name) ? '<span class="ch">●</span>' : ""}<span class="n">${n}</span></a>`;
  if (miss) h += `<a data-g="\u0001missing" class="${T.group === "\u0001missing" ? "on" : ""}" title="Keys the game reads that your file doesn't list (they use their built-in value)">Not in your file<span class="n">${miss}</span></a>`;
  $("#tGroups").innerHTML = h;
  $$("#tGroups a").forEach((a) => a.onclick = () => { T.group = a.dataset.g; renderGroups(); renderKeys(); $("#tList").scrollTop = 0; });
}
const isInt = (v) => Array.isArray(v) ? v.every(Number.isInteger) : Number.isInteger(v);
function isColor(e) {
  return Array.isArray(e.value) && (e.value.length === 3 || e.value.length === 4) && e.value.every((x) => Number.isInteger(x) && x >= 0 && x <= 255) &&
    /col|colou?r|rgb|tint|prim|env|fog|light|glow/i.test(e.key + " " + e.comment);
}
function isToggle(e) {
  const d = T.defaults[e.key];
  if (d && d.lo === 0 && d.hi === 1) return true;
  if (typeof e.value !== "number" || (e.value !== 0 && e.value !== 1)) return false;
  if (/-1|−1|0-|1-|, 2|2 =|3 =/.test(e.comment)) return false; // (more than on/off)
  if (d && typeof d.def === "number" && d.def !== 0 && d.def !== 1) return false;
  return !/scale|speed|mult|size|alpha|zoom|factor|rate|strength|amount|ratio|radius|dist|height|time|frames|sec|range|reach|gap|angle|offset|width|y$|x$|z$/i.test(e.key.split(".").pop());
}
function rangeFor(e, v, i) {
  const d = T.defaults[e.key];
  if (d && d.lo !== undefined && d.hi !== undefined) return [d.lo, d.hi, 1];
  if (isColor(e)) return [0, 255, 1];
  const dv = d ? (Array.isArray(d.def) ? d.def[i] : d.def) : undefined;
  const m = Math.max(Math.abs(v), Math.abs(dv ?? 0), Array.isArray(e.orig) ? Math.abs(e.orig[i] ?? 0) : Math.abs(e.orig || 0));
  const top = m === 0 ? 1 : m * 2;
  const neg = v < 0 || (dv ?? 0) < 0 || /rot|angle|offset|yaw|pitch|roll|_x$|_y$|_z$|pos|tilt|lean/i.test(e.key);
  const intish = Number.isInteger(v) && (dv === undefined || Number.isInteger(dv)) && top >= 4;
  return [neg ? -top : 0, top, intish ? 1 : (top <= 2 ? 0.005 : top / 400)];
}
function hex(rgb) { return "#" + rgb.slice(0, 3).map((x) => x.toString(16).padStart(2, "0")).join(""); }
function rowFor(e, missing) {
  const r = document.createElement("div");
  r.className = "krow" + (T.dirty.has(e.key) ? " changed" : "") + (missing ? " missing" : "");
  const d = T.defaults[e.key];
  const defTxt = d && d.def !== undefined ? fmtVal(d.def) : "—";
  const usedV = T.used[e.key];
  r.innerHTML = `<div class="kname">${esc(e.key)}${e.comment ? `<span class="cm">${esc(e.comment)}</span>` : ""}</div><div class="kval"></div>` +
    `<div class="kmeta" title="${d ? "Read in " + esc(d.file) : "Not read by this version's code (an old key?)"}">built-in ${esc(defTxt)}` +
    (usedV !== undefined ? `<br>in game ${esc(fmtVal(usedV))}` : "") +
    (missing ? `<br><button class="add">Add to file</button>` : (d && d.def !== undefined ? `<br><button class="def">Built-in</button>${T.dirty.has(e.key) ? '<button class="undo">Undo</button>' : ""}` : (T.dirty.has(e.key) ? '<br><button class="undo">Undo</button>' : ""))) + `</div>`;
  const box = $(".kval", r);
  if (missing) {
    box.innerHTML = `<span class="muted">uses ${esc(defTxt)}</span>`;
    $(".add", r).onclick = () => { addKey(e.key, d.def); T.dirty.add(e.key); afterEdit(); toast(`Added ${e.key}`); };
    return r;
  }
  const commit = (v) => { e.value = v; setLine(e); if (JSON.stringify(e.value) === JSON.stringify(e.orig)) T.dirty.delete(e.key); else T.dirty.add(e.key); afterEdit(r, e); };
  if (typeof e.value === "string") {
    const s = document.createElement("input"); s.className = "str"; s.value = e.value; s.onchange = () => commit(s.value); box.appendChild(s);
  } else if (Array.isArray(e.value)) {
    e.value.forEach((x, i) => box.appendChild(numCtl(e, x, i, (nv) => { const a = e.value.slice(); a[i] = nv; commit(a); }, e.value.length > 2)));
    if (isColor(e)) {
      const c = document.createElement("input"); c.type = "color"; c.value = hex(e.value);
      c.oninput = () => { const a = e.value.slice(); a[0] = parseInt(c.value.substr(1, 2), 16); a[1] = parseInt(c.value.substr(3, 2), 16); a[2] = parseInt(c.value.substr(5, 2), 16); commit(a);
        $$("input[type=number]", r).forEach((n, i) => { if (i < 3) n.value = a[i]; }); };
      box.prepend(c);
    }
  } else if (isToggle(e)) {
    const s = document.createElement("div"); s.className = "sw" + (e.value ? " on" : ""); s.title = e.value ? "On (1)" : "Off (0)";
    s.onclick = () => { commit(e.value ? 0 : 1); s.classList.toggle("on", !!e.value); s.title = e.value ? "On (1)" : "Off (0)"; };
    box.appendChild(s);
  } else {
    box.appendChild(numCtl(e, e.value, -1, commit, false));
  }
  const def = $(".def", r);
  if (def) def.onclick = () => { commit(Array.isArray(d.def) && Array.isArray(e.value) ? d.def.slice(0, Math.max(d.def.length, 1)) : d.def); rerow(r, e); };
  const und = $(".undo", r);
  if (und) und.onclick = () => { commit(JSON.parse(JSON.stringify(e.orig))); rerow(r, e); };
  return r;
}
function numCtl(e, v, i, set, compact) {
  const w = document.createElement("span"); w.style.display = "inline-flex"; w.style.gap = "6px"; w.style.alignItems = "center";
  const n = document.createElement("input"); n.type = "number"; n.value = fmtNum(v); n.step = "any";
  const [lo, hi, st] = rangeFor(e, v, Math.max(i, 0));
  if (!compact) {
    const s = document.createElement("input"); s.type = "range"; s.min = Math.min(lo, v); s.max = Math.max(hi, v); s.step = st; s.value = v;
    s.oninput = () => { n.value = s.value; set(parseFloat(s.value)); };
    n.oninput = () => { const x = parseFloat(n.value); if (isFinite(x)) { if (x > +s.max) s.max = x; if (x < +s.min) s.min = x; s.value = x; set(x); } };
    w.append(s, n);
  } else {
    n.style.width = "78px";
    n.oninput = () => { const x = parseFloat(n.value); if (isFinite(x)) set(x); };
    w.append(n);
  }
  // mouse wheel over the number: nudge it
  n.addEventListener("wheel", (ev) => {
    if (document.activeElement !== n) return;
    ev.preventDefault();
    const x = (parseFloat(n.value) || 0) + (ev.deltaY < 0 ? 1 : -1) * (ev.shiftKey ? 10 : 1) * (st >= 1 || Number.isInteger(parseFloat(n.value)) ? 1 : st * 10);
    n.value = fmtNum(x); n.dispatchEvent(new Event("input"));
  }, { passive: false });
  return w;
}
function rerow(r, e) { const n = rowFor(e, false); r.replaceWith(n); }
let liveT;
function afterEdit(r, e) {
  if (r && e) {
    r.classList.toggle("changed", T.dirty.has(e.key));
    // (the meta column's Undo shows once something changed)
    // (the Undo button, added in place: replacing the row would drop a slider mid-drag)
    const meta = $(".kmeta", r), und = $(".undo", r);
    if (T.dirty.has(e.key) && !und && meta) {
      const b = document.createElement("button"); b.className = "undo"; b.textContent = "Undo";
      b.onclick = () => { e.value = JSON.parse(JSON.stringify(e.orig)); setLine(e); T.dirty.delete(e.key); rerow(r, e); afterEdit(); };
      if (!$("button", meta)) meta.appendChild(document.createElement("br"));
      meta.appendChild(b);
    } else if (!T.dirty.has(e.key) && und) und.remove();
  } else { renderGroups(); renderKeys(); }
  updDirty();
  if ($("#tLive").checked) { clearTimeout(liveT); liveT = setTimeout(() => saveTuning(true), 350); }
}
function updDirty() {
  $("#tDirty").textContent = T.dirty.size ? `${T.dirty.size} unsaved` : "";
  $("#tSave").disabled = T.dirty.size === 0;
}
function renderKeys() {
  const q = $("#tSearch").value.toLowerCase().trim();
  const onlyChanged = $("#tChanged").checked, onlyDiff = $("#tDiff").checked;
  const list = $("#tList"); list.innerHTML = "";
  const frag = document.createDocumentFragment();
  if (T.group === "\u0001missing") {
    frag.appendChild(Object.assign(document.createElement("div"), { className: "tsec", textContent: "Read by the game, not in your file (using the built-in value)" }));
    for (const k of missingKeys()) {
      if (q && !k.toLowerCase().includes(q)) continue;
      frag.appendChild(rowFor({ key: k, value: null, comment: "Read in " + T.defaults[k].file }, true));
    }
    list.appendChild(frag); return;
  }
  let sec = null, shown = 0;
  for (const e of T.keys) {
    if (T.group && e.section !== T.group) continue;
    if (q && !(e.key.toLowerCase().includes(q) || e.comment.toLowerCase().includes(q) || e.section.toLowerCase().includes(q))) continue;
    if (onlyChanged && !T.dirty.has(e.key)) continue;
    if (onlyDiff) { const d = T.defaults[e.key]; if (!d || d.def === undefined || JSON.stringify(d.def) === JSON.stringify(e.value)) continue; }
    if (e.section !== sec) { sec = e.section; frag.appendChild(Object.assign(document.createElement("div"), { className: "tsec", textContent: sec })); }
    frag.appendChild(rowFor(e, false)); shown++;
    if (shown > 900) break;
  }
  if (!shown) frag.appendChild(Object.assign(document.createElement("p"), { className: "muted", textContent: "Nothing matches." }));
  list.appendChild(frag);
}
async function saveTuning(live) {
  if (!T.dirty.size && live) return;
  const text = tuningText();
  try { JSON.parse(stripComments(text)); } catch (err) { toast("Not saved: the file wouldn't parse (" + err.message + ")", 5000); return; }
  T.saving = true;
  try {
    // a backup of what was there: at the first save of a run of live edits, and every manual save
    const backup = !live || !T.liveBacked;
    await api("/api/tuning" + (backup ? "?backup=1" : ""), { method: "PUT", body: text });
    if (live) T.liveBacked = true;
    for (const e of T.keys) e.orig = JSON.parse(JSON.stringify(e.value));
    T.dirty.clear(); T.orig = text;
    await refreshState(); T.mtime = state.tuningMtime;
    updDirty(); renderGroups();
    $$(".krow.changed").forEach((r) => r.classList.remove("changed"));
    $$(".krow .undo").forEach((b) => b.remove());
    if (!live) toast(state.running ? "Saved: the game has it now" : "Saved");
  } catch (err) { toast("Not saved: " + err.message, 5000); }
  T.saving = false;
}
$("#tSave").onclick = () => saveTuning(false);
$("#tUndo").onclick = () => { if (!T.dirty.size || confirm("Throw away the unsaved changes?")) { parseTuning(T.orig); T.dirty.clear(); renderGroups(); renderKeys(); updDirty(); } };
$("#tSearch").oninput = () => { clearTimeout(renderKeys.t); renderKeys.t = setTimeout(renderKeys, 120); };
$("#tChanged").onchange = renderKeys;
$("#tDiff").onchange = renderKeys;
$("#tLive").onchange = () => { try { localStorage.setItem("gdfws.live", $("#tLive").checked ? "1" : ""); } catch (e) {} if ($("#tLive").checked && T.dirty.size) saveTuning(true); };
document.addEventListener("keydown", (e) => {
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "s") { e.preventDefault(); saveTuning(false); }
  if (e.key === "/" && document.activeElement.tagName !== "INPUT" && document.activeElement.tagName !== "TEXTAREA") {
    e.preventDefault(); showTab("tuning"); $("#tSearch").focus();
  }
});
window.addEventListener("beforeunload", (e) => { if (T.dirty.size) { e.preventDefault(); e.returnValue = ""; } });
$("#tBackups").onclick = async () => {
  const names = await (await api("/api/backups")).json();
  $("#bkList").innerHTML = names.length ? names.map((n) => `<div><span>${esc(n)}</span><button data-n="${esc(n)}">Load into editor</button></div>`).join("") : '<p class="muted">None yet.</p>';
  $$("#bkList button").forEach((b) => b.onclick = async () => {
    const text = await (await api("/api/backup?name=" + encodeURIComponent(b.dataset.n))).text();
    const cur = {}; T.keys.forEach((e) => cur[e.key] = JSON.stringify(e.value));
    parseTuning(text);
    T.dirty.clear();
    for (const e of T.keys) { if (cur[e.key] !== JSON.stringify(e.value)) T.dirty.add(e.key); e.orig = cur[e.key] ? JSON.parse(cur[e.key]) : e.value; }
    renderGroups(); renderKeys(); updDirty(); $("#bkDlg").close();
    toast("Backup loaded: Save to put it back", 3500);
  });
  $("#bkDlg").showModal();
};

// ---------- JOURNEY ----------
let RELEASES = [];
function md(s, q) {
  const lines = String(s).replace(/\r/g, "").split("\n");
  let h = "", inList = false;
  const inline = (t) => {
    let x = esc(t).replace(/`([^`]+)`/g, "<code>$1</code>").replace(/\*\*([^*]+)\*\*/g, "<b>$1</b>").replace(/\*([^*]+)\*/g, "<i>$1</i>");
    if (q) x = x.replace(new RegExp("(" + q.replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + ")(?![^<]*>)", "gi"), "<mark>$1</mark>");
    return x;
  };
  for (const l of lines) {
    const t = l.trim();
    if (/^[-*] /.test(t)) { if (!inList) { h += "<ul>"; inList = true; } h += "<li>" + inline(t.slice(2)) + "</li>"; continue; }
    if (inList && /^\s{2,}[-*] /.test(l)) { h += "<li style='margin-left:16px'>" + inline(t.slice(2)) + "</li>"; continue; }
    if (inList) { h += "</ul>"; inList = false; }
    if (/^#+ /.test(t)) h += "<h4>" + inline(t.replace(/^#+ /, "")) + "</h4>";
    else if (t) h += "<p style='margin:4px 0'>" + inline(t) + "</p>";
  }
  if (inList) h += "</ul>";
  return h;
}
async function loadJourney() {
  RELEASES = await (await api("releases.json")).json();
  const dates = RELEASES.map((r) => new Date(r.date)).sort((a, b) => a - b);
  const days = Math.round((dates[dates.length - 1] - dates[0]) / 864e5) + 1;
  $("#jStats").textContent = `${RELEASES.length} releases over ${days} days · ${dates[0].toLocaleDateString()} to ${dates[dates.length - 1].toLocaleDateString()}`;
  $("#ver").textContent = `Play as Ganondorf ${RELEASES[0].tag} · private editing suite`;
  renderJourney();
}
function renderJourney() {
  const q = $("#jSearch").value.trim();
  const ql = q.toLowerCase();
  $("#jList").innerHTML = RELEASES.filter((r) => !ql || (r.tag + " " + r.body).toLowerCase().includes(ql)).map((r) =>
    `<div class="rel"><h3>${esc(r.tag)}<small>${new Date(r.date).toLocaleString([], { dateStyle: "medium", timeStyle: "short" })}</small></h3><div class="body">${md(r.body || "(no notes)", q)}</div></div>`).join("") ||
    '<p class="muted">Nothing matches.</p>';
}
$("#jSearch").oninput = () => { clearTimeout(renderJourney.t); renderJourney.t = setTimeout(renderJourney, 150); };

// ---------- LOG ----------
let logText = "";
async function loadLog() {
  try { logText = await (await api("/api/log")).text(); } catch (e) { logText = "(no game log yet: " + e.message + ")"; }
  renderLog();
}
function renderLog() {
  const q = $("#lSearch").value.toLowerCase(), gdf = $("#lGdf").checked;
  let lines = logText.split(/\r?\n/);
  if (gdf) lines = lines.filter((l) => /\[Gdf|Ganondorf|gdf_/i.test(l));
  if (q) lines = lines.filter((l) => l.toLowerCase().includes(q));
  const box = $("#lText");
  const atEnd = box.scrollTop + box.clientHeight >= box.scrollHeight - 30;
  box.textContent = lines.slice(-3000).join("\n") || "(no lines match)";
  if (atEnd || $("#lAuto").checked) box.scrollTop = box.scrollHeight;
}
$("#lSearch").oninput = renderLog;
$("#lGdf").onchange = renderLog;
$("#lRefresh").onclick = loadLog;
setInterval(() => { if ($("#lAuto").checked && $("#log").classList.contains("on")) loadLog(); }, 2000);

// ---------- start ----------
(async () => {
  try { if (localStorage.getItem("gdfws.live")) $("#tLive").checked = true; } catch (e) {}
  await refreshState();
  try { T.defaults = await (await api("defaults.json")).json(); } catch (e) { T.defaults = {}; }
  await Promise.all([loadBoard(), loadTuning(), loadJourney()]);
  let tab = "board"; try { tab = localStorage.getItem("gdfws.tab") || "board"; } catch (e) {}
  showTab(tab);
})();
