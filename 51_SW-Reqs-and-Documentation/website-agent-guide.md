# Website Agent Guide

> **Purpose:** This file is the single source of truth for any agent (AI or human) that modifies
> the embedded website in `src/website.h`. Read this before making any change to the HTML/CSS/JS.
> It documents the design style to be preserved, the current implementation status, and the
> outstanding content work items.

---

## 1 · Design Philosophy — Never Change These Rules

| Rule | Rationale |
|---|---|
| Monospace font everywhere (`font-family:monospace`) | Matches embedded / terminal aesthetic |
| Dark background `#111` body, `#0d1b2a` panels | Low eye-strain, fits hardware context |
| Blue accent color `#4a9eff` for headings and active tab | Single accent, no decorative colors |
| Max content width `700px` | Readable on phone, works on any screen |
| All CSS inlined, minified, no external resources | Must work with no internet, served from ESP flash |
| All JS inlined, vanilla (no libraries) | Flash budget and offline requirement |
| Compact sizing: `font-size:12–14px`, `padding:3–7px` | Fits as much info as possible on small screens |
| Status badges in header — color encodes severity | Green = ok / Blue = active / Yellow = warning / Red = fault |
| Tabs use bottom-border highlight, not background fill | Low-visual-weight navigation |
| Form feedback via inline `.m.ok` / `.m.er` message divs | No alert() popups, no page reloads |

---

## 2 · CSS Design Tokens

These values appear repeatedly. **Do not introduce new values**; reuse these.

### Colors

```
Background body:     #111
Background panel:    #0d1b2a   (header, nav, inputs)
Background panel 2:  #0d2137   (status badges)
Border default:      #1e3a5f
Border subtle:       #1a1a1a   (log box)
Border subtle2:      #222      (table header)

Accent blue:         #4a9eff   (h3 headings, active tab)
Text main:           #ddd
Text dim:            #999      (labels)
Text very dim:       #888      (tab inactive, table header)
Text faint:          #666      (descriptive sub-text)
Text darkest:        #555      (placeholder / empty state)

Badge green border:  #1a6b1a  · text #7ddb7d  → class .st.g
Badge blue border:   #1a4a8a  · text #7aadff  → class .st.b
Badge yellow border: #8a6a00  · text #ffd070  → class .st.y
Badge red border:    #8a1a1a  · text #ff8080  → class .st.r

Button normal:       #0d4070 → hover #1458a0   → class .btn
Button danger:       #6a1a1a → hover #8a2a2a   → class .btn.red
Button reboot:       #7a1a1a (inline on #rb)
```

### Reusable CSS Classes

| Class | Purpose |
|---|---|
| `.st` | Status badge pill in header |
| `.st.g / .b / .y / .r` | Severity color variants |
| `.tb` | Tab button |
| `.tb.on` | Active tab |
| `.pn` | Tab panel (hidden by default) |
| `.pn.on` | Visible tab panel |
| `h3` | Section heading inside panel (blue, uppercase, letter-spaced) |
| `.rw` | Form row — label + control side by side |
| `.rw label` | 120px wide dim label |
| `.lb` | Monospace log view box (dark, scrollable, max-height 300px) |
| `.btn` | Standard action button |
| `.btn.red` | Destructive action button |
| `.m.ok / .m.er` | Inline feedback message (auto-hides after 5 s) |

---

## 3 · Header Badges — Target State

Order (left → right), all rendered as `<span class="st" id="...">`:

| DOM id | Content | Color logic |
|---|---|---|
| `#su` | `Up: Xd Xh Xm` | no color class |
| `#sd` | `YYYY-MM-DD HH:MM:SS` | no color class |
| `#sh` | `Heap: XXkB` | red < 8 kB · yellow < 16 kB · none otherwise |
| `#sc2` | `CPU: X.X%` | green ≤ 50% · yellow ≤ 80% · red > 80% |
| `#sm` | `Opp-Mode: <mode> (Xm Xs)` | blue = Charging · green = Feeding · red = Off · none otherwise |
| `#sb` | `Battery: <status>` | green = ids 4–6 · red = ids 0–1 · yellow otherwise |
| `#sv` | `XX.XV` | no color class |
| `#sc` | `XX% SoC` | green > 50% · yellow > 20% · red otherwise |

**Currently missing:** `#sc2` CPU badge. CPU load is already calculated in `main.cpp` as `cpuLoad`
(formula: `1000.0f / rawLoopCount * 100.0f`, reset every second). It must be exposed in
`/api/status` as `cpu_pct` (float, one decimal).

---

## 4 · Tab Inventory — Target State

Tab order matches `reqs_website.md` exactly:

| # | Tab label | Nav id | Panel id | Status |
|---|---|---|---|---|
| 1 | WLAN | `wlan` | `pn-wlan` | ✅ Done |
| 2 | Boot-Log | `bl` | `pn-bl` | ✅ Done |
| 3 | Error-Log | `el` | `pn-el` | ⚠️ Partial — see §5.1 |
| 4 | Running-Log | `rl` | `pn-rl` | ❌ Missing — see §5.2 |
| 5 | Clock | `ck` | `pn-ck` | ✅ Done |
| 6 | Manual Status | `ms` | `pn-ms` | ✅ Done |
| 7 | Timer Events | `te` | `pn-te` | ✅ Done |
| 8 | Rule Events | `ru` | `pn-ru` | ⚠️ Name wrong — currently "Rules", must be "Rule Events" |

---

## 5 · Outstanding Work Items

### 5.1 Error-Log — split into two views

**Requirement (`reqs_website.md`):**
> Show 2 separate line views in top and bottom for the below 2 kinds of error buffers.
> Show Log lines from `ErrorInitialLogLines` buffer on top.
> Show Log lines from `ErrorRollingLogLines` buffer below.
> Provide a **common** refresh button for the 2 log views.

**Current implementation:** Single `.lb` div (`#elb`), single `GET /api/logs/errors`.

**Target HTML structure in `pn-el`:**
```html
<div class="pn" id="pn-el">
 <h3>Error Log — Initial
  <button class="btn" onclick="loadEL()" style="margin-left:8px">Refresh</button>
 </h3>
 <p style="font-size:11px;color:#666;margin-top:4px">
  Errors captured during boot / initialisation phase.
 </p>
 <div class="lb" id="elib">Loading...</div>

 <h3 style="margin-top:14px">Error Log — Rolling</h3>
 <p style="font-size:11px;color:#666;margin-top:4px">
  Most recent runtime errors (ring buffer).
 </p>
 <div class="lb" id="erlb">Loading...</div>
</div>
```

**Target API:** `GET /api/logs/errors` must return:
```json
{ "initial": ["line1", "line2"], "rolling": ["line1", "line2"] }
```

**Target JS `loadEL()`:**
```js
function loadEL(){
 fetch('/api/logs/errors').then(function(r){return r.json();}).then(function(d){
  document.getElementById('elib').textContent=d.initial.length?d.initial.join('\n'):'(empty)';
  document.getElementById('erlb').textContent=d.rolling.length?d.rolling.join('\n'):'(no errors recorded)';
 }).catch(function(){
  document.getElementById('elib').textContent='Error loading log.';
  document.getElementById('erlb').textContent='Error loading log.';
 });
}
```

---

### 5.2 Running-Log tab — add after Error-Log

**Requirement:** Show lines from `GeneralLogLines` buffer. Provide a refresh button.

**Target HTML (full panel, insert after `pn-el`):**
```html
<div class="pn" id="pn-rl">
 <h3>Running Log <button class="btn" onclick="loadRL()" style="margin-left:8px">Refresh</button></h3>
 <p style="font-size:11px;color:#666;margin-top:4px">Live general log (ring buffer, latest first).</p>
 <div class="lb" id="rlb">Loading...</div>
</div>
```

**Nav button (insert after Boot-Log button in `<nav>`):**
```html
<button class="tb" onclick="show('rl',this)">Running-Log</button>
```

**Target API:** `GET /api/logs/running` → `{ "lines": ["..."] }`

**Target JS:**
```js
function loadRL(){
 fetch('/api/logs/running').then(function(r){return r.json();}).then(function(d){
  document.getElementById('rlb').textContent=d.lines.length?d.lines.join('\n'):'(empty)';
 }).catch(function(){document.getElementById('rlb').textContent='Error loading log.';});
}
```

**Wire into `show()`:**
```js
if(t==='rl')loadRL();
```

---

### 5.3 CPU badge — add to header

**Add to `<div id="hdr">` after `#sh`:**
```html
<span class="st" id="sc2">...</span>
```

**Add to `upd()` inside the `.then(function(d){...})` block:**
```js
var cc=document.getElementById('sc2');
cc.textContent='CPU: '+d.cpu_pct.toFixed(1)+'%';
cc.className='st '+(d.cpu_pct>80?'r':d.cpu_pct>50?'y':'g');
```

**Backend:** expose `cpu_pct` (float, calculated from `rawLoopCount`) in `/api/status` JSON.

---

### 5.4 Rule Events — rename tab button

Change nav button label from `Rules` to `Rule Events`:
```html
<!-- before -->
<button class="tb" onclick="show('ru',this)">Rules</button>
<!-- after -->
<button class="tb" onclick="show('ru',this)">Rule Events</button>
```

---

## 6 · API Endpoint Inventory

| Method | Path | Used by | Status |
|---|---|---|---|
| `GET` | `/api/status` | Header auto-refresh (2 s) | ✅ — needs `cpu_pct` added |
| `GET` | `/api/wifi` | WLAN tab | ✅ |
| `POST` | `/api/wifi/connect` | WLAN manual connect | ✅ |
| `POST` | `/api/wifi/reset` | WLAN reset | ✅ |
| `GET` | `/api/logs/boot` | Boot-Log tab | ✅ |
| `GET` | `/api/logs/errors` | Error-Log tab | ⚠️ needs split into `initial` + `rolling` keys |
| `GET` | `/api/logs/running` | Running-Log tab | ❌ missing |
| `GET` | `/api/clock` | Clock tab | ✅ |
| `POST` | `/api/clock` | Clock tab | ✅ |
| `POST` | `/api/mode` | Manual Status tab | ✅ |
| `GET` | `/api/timers` | Timer Events tab | ✅ |
| `POST` | `/api/timer` | Timer Events tab | ✅ |
| `POST` | `/api/reboot` | Reboot button | ✅ |
