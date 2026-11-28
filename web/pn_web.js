// ParlorNet Play, the web platform: everything in core/platform.h that a browser does, as an Emscripten JS library.
// The canvas and its input, the clock, the WebSocket to the Play extension, storage, sound, full screen, the
// hidden text input, the sign-in form for password managers, what screen readers hear, the glyphs and the
// address. The drawing is in pn_gl.js.

var PnWeb = {
  $PNW__deps: ['$PNGL', '$stringToUTF8', '$UTF8ToString', '$lengthBytesUTF8'],
  $PNW: {
    cv: null, ws: null, open: false, live: null, input: null, cred: null, timers: {}, raf: 0, audio: null,
    // the C strings the core gets are made here: malloc'd, given to the core, freed after the call
    withStr: function (s, fn) {
      var n = lengthBytesUTF8(s) + 1, p = _malloc(n);
      stringToUTF8(s, p, n);
      try { return fn(p, n - 1); } finally { _free(p); }
    },
    put: function (s, out, size) { if (size > 0) stringToUTF8(s, out, size); },
    key: function (e) {
      var K = {Enter: 0x100, Escape: 0x101, Tab: 0x102, Backspace: 0x103, ArrowLeft: 0x104, ArrowRight: 0x105, ArrowUp: 0x106,
               ArrowDown: 0x107, PageUp: 0x108, PageDown: 0x109, Home: 0x10A, End: 0x10B, Delete: 0x10C};
      if (K[e.key]) return K[e.key];
      if (e.key && e.key.length === 1) { var c = e.key.charCodeAt(0); return c < 128 ? c : 0; }
      return 0;
    },
    mods: function (e) { return (e.shiftKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.altKey ? 4 : 0) | (e.metaKey ? 8 : 0); },
    // the canvas and the events, once the module is ready
    start: function () {
      var cv = PNW.cv = document.getElementById("pn");
      PNW.live = document.getElementById("pn-live");
      try { PNGL.init(cv); }
      catch (e) { cv.hidden = true; document.getElementById("pn-nogl").hidden = false; return; }
      cv.addEventListener("contextmenu", function (e) { e.preventDefault(); });
      ["pointerdown", "pointermove", "pointerup", "pointercancel", "pointerleave"].forEach(function (k, i) {
        cv.addEventListener(k, function (e) {
          if (i === 0) {
            try { cv.setPointerCapture(e.pointerId); } catch (x) { /* */ }
            if (document.activeElement !== PNW.input) cv.focus({preventScroll: true});
            e.preventDefault();
          }
          var b = cv.getBoundingClientRect();
          _pn_pointer(i + 1, e.clientX - b.left, e.clientY - b.top, e.pointerId, e.pointerType === "mouse" ? 0 : 1, PNW.mods(e));
        });
      });
      cv.addEventListener("wheel", function (e) {
        var b = cv.getBoundingClientRect(), k = e.deltaMode === 1 ? 16 : e.deltaMode === 2 ? b.height : 1;
        _pn_wheel(e.clientX - b.left, e.clientY - b.top, e.deltaX * k, e.deltaY * k, PNW.mods(e));
        e.preventDefault();
      }, {passive: false});
      document.addEventListener("keydown", function (e) {
        if (PNW.cred && PNW.cred.contains(e.target)) return;      // the sign-in form's own keys
        var k = PNW.key(e), intext = e.target === PNW.input ? 1 : 0;
        if (!k || e.isComposing) return;
        if (_pn_key(k, PNW.mods(e), intext)) e.preventDefault();
      });
      if (window.ResizeObserver) new ResizeObserver(function () { _pn_resize(); }).observe(cv);
      window.addEventListener("resize", function () { _pn_resize(); });
      document.addEventListener("visibilitychange", function () { _pn_visible(document.hidden ? 0 : 1); });
      window.addEventListener("hashchange", function () { _pn_route(); });
      ["fullscreenchange", "webkitfullscreenchange"].forEach(function (ev) {
        document.addEventListener(ev, function () {
          if (!(document.fullscreenElement || document.webkitFullscreenElement)) document.body.classList.remove("pn-full");
          _pn_resize();
        });
      });
      cv.focus({preventScroll: true});
      _pn_start();
    },
    // the glyphs' canvas, kept for every atlas
    gc: null,
    sound: function (kind) {
      try {
        var A = PNW.audio = PNW.audio || new (window.AudioContext || window.webkitAudioContext)(), t = A.currentTime;
        var knock = function (at, freq, len, vol) {
          var o = A.createOscillator(), g = A.createGain();
          o.type = "triangle"; o.frequency.setValueAtTime(freq, at); o.frequency.exponentialRampToValueAtTime(freq * 0.5, at + len);
          g.gain.setValueAtTime(vol, at); g.gain.exponentialRampToValueAtTime(0.001, at + len);
          o.connect(g); g.connect(A.destination); o.start(at); o.stop(at + len + 0.02);
        };
        var noise = function (at, len, vol, hp) {
          var n = Math.floor(A.sampleRate * len), b = A.createBuffer(1, n, A.sampleRate), d = b.getChannelData(0);
          for (var i = 0; i < n; i++) d[i] = (Math.random() * 2 - 1) * Math.pow(1 - i / n, 3);
          var s = A.createBufferSource(), f = A.createBiquadFilter(), g = A.createGain();
          f.type = "bandpass"; f.frequency.value = hp || 2400; f.Q.value = 1.2; g.gain.value = vol;
          s.buffer = b; s.connect(f); f.connect(g); g.connect(A.destination); s.start(at);
        };
        if (kind === 1) { knock(t, 420, 0.09, 0.25); noise(t, 0.05, 0.25, 3000); }
        else if (kind === 2) noise(t, 0.04, 0.12, 4200);
        else if (kind === 3) { knock(t, 620, 0.06, 0.18); noise(t, 0.04, 0.2, 2200); }
        else if (kind === 4) { for (var i = 0; i < 7; i++) noise(t + i * 0.06 + Math.random() * 0.03, 0.035, 0.22, 1800 + Math.random() * 1500); }
        else if (kind === 5) { knock(t, 880, 0.18, 0.12); knock(t + 0.12, 1320, 0.25, 0.1); }
        else if (kind === 6) { knock(t, 660, 0.3, 0.12); knock(t + 0.15, 990, 0.3, 0.12); knock(t + 0.3, 1320, 0.4, 0.1); }
        else if (kind === 7) knock(t, 180, 0.18, 0.2);
        else if (kind === 8) knock(t, 1180, 0.08, 0.06);
      } catch (e) { /* no sound */ }
    },
    meta: function (n) { var m = document.querySelector('meta[name="' + n + '"]'); return m ? m.content : ""; }
  },

  pn_web_start__deps: ['$PNW'],
  pn_web_start: function () { PNW.start(); },
  pf_has__deps: ['$PNW'],
  pf_has: function (f) {
    var have = 0x01 | 0x04 | 0x08 | 0x10 | 0x20;       // the sign-in form, the address, the session, full screen, links
    if (PNW.meta("pn-push")) have |= 0x02;
    return (have & f) ? 1 : 0;
  },
  pf_size__deps: ['$PNW'],
  pf_size: function (w, h, s) {
    var cv = PNW.cv, dpr = Math.min(window.devicePixelRatio || 1, 3), cw = cv.clientWidth || 1, ch = cv.clientHeight || 1;
    if (cw * dpr > 8192) dpr = 8192 / cw;
    var W = Math.max(1, Math.round(cw * dpr)), H = Math.max(1, Math.round(ch * dpr));
    if (cv.width !== W || cv.height !== H) { cv.width = W; cv.height = H; }
    HEAP32[w >> 2] = cw; HEAP32[h >> 2] = ch; HEAPF32[s >> 2] = W / cw;
  },
  pf_redraw__deps: ['$PNW'],
  pf_redraw: function () {
    if (PNW.raf) return;
    PNW.raf = requestAnimationFrame(function () { PNW.raf = 0; _pn_frame(); });
  },
  pf_now_ms: function () { return performance.now(); },
  pf_timer__deps: ['$PNW'],
  pf_timer: function (id, ms) {
    clearTimeout(PNW.timers[id]);
    PNW.timers[id] = setTimeout(function () { delete PNW.timers[id]; _pn_timer(id); }, ms);
  },
  // ---- the connection: lines over the Play extension's WebSocket, each line a message ----
  pf_conn_open__deps: ['$PNW'],
  pf_conn_open: function () {
    if (PNW.ws) return;
    var url = (location.protocol === "https:" ? "wss://" : "ws://") + location.host + "/play/ws", ws;
    try { ws = new WebSocket(url, "parlornet1"); } catch (e) { setTimeout(function () { _pn_conn_down(); }, 0); return; }
    PNW.ws = ws;
    ws.onopen = function () { PNW.open = true; _pn_conn_up(); };
    ws.onmessage = function (ev) { PNW.withStr(String(ev.data) + "\n", function (p, n) { _pn_conn_bytes(p, n); }); };
    ws.onclose = function () { PNW.ws = null; PNW.open = false; _pn_conn_down(); };
    ws.onerror = function () { /* onclose follows */ };
  },
  pf_conn_send__deps: ['$PNW'],
  pf_conn_send: function (p) { if (PNW.ws && PNW.open) PNW.ws.send(UTF8ToString(p)); },
  pf_conn_close__deps: ['$PNW'],
  pf_conn_close: function () { if (PNW.ws) PNW.ws.close(); },
  pf_conn_open_now__deps: ['$PNW'],
  pf_conn_open_now: function () { return PNW.open ? 1 : 0; },
  // ---- storage ----
  pf_store_get__deps: ['$PNW'],
  pf_store_get: function (k, out, size) {
    var v = null;
    try { v = localStorage.getItem("pn-" + UTF8ToString(k)); } catch (e) { /* none */ }
    if (v === null) return -1;
    PNW.put(v, out, size);
    return lengthBytesUTF8(v);
  },
  pf_store_set: function (k, v) {
    try { if (v) localStorage.setItem("pn-" + UTF8ToString(k), UTF8ToString(v)); else localStorage.removeItem("pn-" + UTF8ToString(k)); }
    catch (e) { /* private mode */ }
  },
  pf_sound__deps: ['$PNW'],
  pf_sound: function (k) { PNW.sound(k); },
  // ---- full screen: the canvas, through the Fullscreen API, or the window where the browser can't ----
  pf_fullscreen__deps: ['$PNW'],
  pf_fullscreen: function (on) {
    var cv = PNW.cv, fe = document.fullscreenElement || document.webkitFullscreenElement;
    if (on) {
      document.body.classList.add("pn-full");
      var rq = cv.requestFullscreen || cv.webkitRequestFullscreen;
      if (rq && !fe) { try { var p = rq.call(cv); if (p && p.catch) p.catch(function () {}); } catch (e) { /* */ } }
    } else {
      document.body.classList.remove("pn-full");
      if (fe) (document.exitFullscreen || document.webkitExitFullscreen).call(document);
    }
    setTimeout(function () { _pn_resize(); }, 60);
  },
  pf_is_fullscreen: function () { return (document.fullscreenElement || document.webkitFullscreenElement || document.body.classList.contains("pn-full")) ? 1 : 0; },
  // ---- the hidden text input: invisible over the field, so a phone's keyboard and an input method open there ----
  pf_text_begin__deps: ['$PNW'],
  pf_text_begin: function (v, kind, max, label, x, y, w, h) {
    var inp = PNW.input;
    if (!inp) {
      inp = PNW.input = document.createElement("input");
      inp.id = "pn-text"; inp.className = "pn-text";
      ["autocomplete", "autocapitalize", "autocorrect"].forEach(function (a) { inp.setAttribute(a, "off"); });
      inp.setAttribute("spellcheck", "false");
      document.body.appendChild(inp);
      var sync = function () {
        if (!PNW.textOn) return;
        PNW.withStr(inp.value, function (p) { _pn_text(p, inp.selectionStart || 0); });
      };
      ["input", "select", "keyup", "compositionupdate", "compositionend"].forEach(function (ev) { inp.addEventListener(ev, function () { setTimeout(sync, 0); }); });
    }
    PNW.textOn = true;
    inp.type = kind === 1 ? "email" : "text";
    inp.setAttribute("inputmode", kind === 1 ? "email" : "text");
    inp.setAttribute("aria-label", UTF8ToString(label));
    inp.maxLength = max > 0 ? max : 524288;
    inp.value = UTF8ToString(v);
    var s = inp.style; s.left = x + "px"; s.top = y + "px"; s.width = w + "px"; s.height = h + "px";
    inp.focus({preventScroll: true});
    try { inp.setSelectionRange(inp.value.length, inp.value.length); } catch (e) { /* */ }
  },
  pf_text_place__deps: ['$PNW'],
  pf_text_place: function (x, y, w, h) {
    if (!PNW.input) return;
    var s = PNW.input.style; s.left = x + "px"; s.top = y + "px"; s.width = w + "px"; s.height = h + "px";
  },
  pf_text_end__deps: ['$PNW'],
  pf_text_end: function () {
    PNW.textOn = false;
    if (PNW.input && document.activeElement === PNW.input) PNW.cv.focus({preventScroll: true});
  },
  // ---- what screen readers hear ----
  pf_say__deps: ['$PNW'],
  pf_say: function (t) {
    var s = UTF8ToString(t), l = PNW.live;
    if (!l) return;
    l.textContent = "";
    setTimeout(function () { l.textContent = s; }, 30);
  },
  pf_label__deps: ['$PNW'],
  pf_label: function (t) { var s = UTF8ToString(t); if (PNW.cv.getAttribute("aria-label") !== s) PNW.cv.setAttribute("aria-label", s); },
  // ---- the glyphs: drawn once with the browser's own fonts into an 8-bit coverage image in the core's memory ----
  pf_glyphs__deps: ['$PNW'],
  pf_glyphs: function (px, weight, codes, count, mask, w, maxh, cell, xs, ys, cws, advs) {
    var c = document.createElement("canvas"), font = weight + " " + px + "px \"Avenir Next\", \"Segoe UI\", \"Helvetica Neue\", Helvetica, Arial, sans-serif";
    var m = c.getContext("2d"), X = 0, Y = 0, place = [];
    m.font = font;
    for (var i = 0; i < count; i++) {
      var ch = String.fromCodePoint(HEAPU32[(codes >> 2) + i]), adv = m.measureText(ch).width, cw = Math.ceil(adv) + 4;
      if (X + cw > w) { X = 0; Y += cell; }
      if (Y + cell > maxh) return -1;
      place.push([ch, X, Y]);
      HEAP32[(xs >> 2) + i] = X; HEAP32[(ys >> 2) + i] = Y; HEAP32[(cws >> 2) + i] = cw; HEAP32[(advs >> 2) + i] = Math.round(adv * 64);
      X += cw;
    }
    var used = Y + cell;
    c.width = w; c.height = used;
    m = c.getContext("2d");
    m.font = font; m.fillStyle = "#fff"; m.textBaseline = "middle";
    place.forEach(function (p) { m.fillText(p[0], p[1] + 2, p[2] + cell / 2 + px * 0.04); });
    var d = m.getImageData(0, 0, w, used).data;
    for (var k = 0, n = w * used; k < n; k++) HEAPU8[mask + k] = d[k * 4 + 3];
    return used;
  },
  pf_open_url: function (u) { window.open(UTF8ToString(u), "_blank", "noopener"); },
  // ---- the sign-in form: real inputs over the canvas, so password managers fill it and offer to save it ----
  pf_cred_open__deps: ['$PNW'],
  pf_cred_open: function (kind, name, label, button) {
    if (PNW.cred) PNW.cred.remove();
    var f = document.createElement("form"), user = document.createElement("input"), pass = document.createElement("input"), b = document.createElement("button");
    f.className = "pn-cred"; f.method = "post"; f.action = "#";
    user.name = "username"; user.id = "pn-cred-name"; user.setAttribute("autocomplete", "username");
    user.setAttribute("autocapitalize", "off"); user.setAttribute("spellcheck", "false"); user.maxLength = 12;
    user.setAttribute("aria-label", "Name"); user.value = UTF8ToString(name);
    pass.type = "password"; pass.name = "password"; pass.id = "pn-cred-secret"; pass.setAttribute("aria-label", UTF8ToString(label));
    pass.setAttribute("autocomplete", kind === 2 ? "new-password" : kind === 1 ? "current-password" : "one-time-code");
    b.type = "submit"; b.textContent = UTF8ToString(button);
    f.appendChild(user); f.appendChild(pass); f.appendChild(b);
    if (kind !== 1) { user.className = "pn-cred-hidden"; user.tabIndex = -1; }
    f.addEventListener("submit", function (e) {
      e.preventDefault();
      PNW.withStr(user.value, function (pn) { PNW.withStr(pass.value, function (ps) { _pn_cred_submit(pn, ps); }); });
    });
    f.addEventListener("keydown", function (e) { if (e.key === "Escape") { e.preventDefault(); _pn_cred_cancel(); } });
    document.body.appendChild(f);
    PNW.cred = f;
    setTimeout(function () { (kind === 1 && !user.value ? user : pass).focus({preventScroll: true}); }, 0);
  },
  pf_cred_place__deps: ['$PNW'],
  pf_cred_place: function (field, x, y, w, h) {
    if (!PNW.cred) return;
    var e = PNW.cred.children[field];
    if (e) { var s = e.style; s.left = x + "px"; s.top = y + "px"; s.width = w + "px"; s.height = h + "px"; }
  },
  pf_cred_close__deps: ['$PNW'],
  pf_cred_close: function () {
    if (!PNW.cred) return;
    var had = PNW.cred.contains(document.activeElement);
    PNW.cred.remove(); PNW.cred = null;
    if (had) PNW.cv.focus({preventScroll: true});
  },
  // ---- the address of each screen ----
  pf_route_get__deps: ['$PNW'],
  pf_route_get: function (out, size) { PNW.put(location.hash, out, size); },
  pf_route_set: function (r, replace) {
    var h = UTF8ToString(r);
    if (replace) history.replaceState(null, "", h);
    else if (location.hash !== h) location.hash = h;
  },
  // ---- the Play extension's session cookie, so a reload resumes (SES) ----
  pf_session_keep: function (h) {
    fetch("/play/session", {method: "POST", credentials: "same-origin", body: "h=" + encodeURIComponent(UTF8ToString(h)),
                            headers: {"Content-Type": "application/x-www-form-urlencoded"}}).catch(function () {});
  },
  pf_session_forget: function () {
    fetch("/play/session", {method: "POST", credentials: "same-origin", body: "out=1",
                            headers: {"Content-Type": "application/x-www-form-urlencoded"}}).catch(function () {});
  },
  // ---- notifications: the next stage brings them; until then the core hears that they are not offered ----
  pf_push_state: function () { setTimeout(function () { _pn_push_state(0, 0); }, 0); },
  pf_push_on: function (k) { setTimeout(function () { _pn_push_state(0, 0); }, 0); },
  pf_push_off: function () { setTimeout(function () { _pn_push_state(0, 0); }, 0); },
  pf_push_kinds: function (k) {},
  // ---- what this client says it is: the browser and the system, from Client Hints or the User-Agent string ----
  pf_client__deps: ['$PNW'],
  pf_client: function (prog, ps, mach, ms) {
    var nav = navigator, ua = String(nav.userAgent || ""), d = nav.userAgentData, browser = "", ver = "", sys = "", i, m;
    var BRANDS = [["Microsoft Edge", "Edge"], ["Opera", "Opera"], ["Samsung Internet", "Samsung Internet"], ["Vivaldi", "Vivaldi"],
                  ["Brave", "Brave"], ["Google Chrome", "Chrome"], ["Chromium", "Chromium"]];
    var UAS = [[/\bEdg(?:e|A|iOS)?\/(\d+)/, "Edge"], [/\b(?:OPR|OPiOS)\/(\d+)/, "Opera"], [/\bSamsungBrowser\/(\d+)/, "Samsung Internet"],
               [/\b(?:Firefox|FxiOS)\/(\d+)/, "Firefox"], [/\bCriOS\/(\d+)/, "Chrome"], [/\bChrome\/(\d+)/, "Chrome"],
               [/\bVersion\/(\d+)[\d.]*(?: Mobile\/\S+)? Safari\//, "Safari"]];
    var PLAT = {"macos": "macOS", "windows": "Windows", "android": "Android", "linux": "Linux", "chrome os": "ChromeOS", "chromeos": "ChromeOS", "chromium os": "ChromeOS", "ios": "iPhone"};
    var brands = d && d.brands && d.brands.length ? d.brands : [];
    for (i = 0; i < BRANDS.length && !browser; i++) for (var j = 0; j < brands.length; j++) if (brands[j].brand === BRANDS[i][0]) { browser = BRANDS[i][1]; ver = brands[j].version; break; }
    for (i = 0; i < UAS.length && !browser; i++) { m = UAS[i][0].exec(ua); if (m) { browser = UAS[i][1]; ver = m[1]; } }
    if (d && d.platform) sys = PLAT[String(d.platform).toLowerCase()] || "";
    if (!sys) {
      if (/\biPad\b/.test(ua) || (/\bMacintosh\b/.test(ua) && nav.maxTouchPoints > 1)) sys = "iPad";
      else if (/\biPhone\b/.test(ua)) sys = "iPhone";
      else if (/\bAndroid\b/.test(ua)) sys = "Android";
      else if (/\bCrOS\b/.test(ua)) sys = "ChromeOS";
      else if (/\bWindows\b/.test(ua)) sys = "Windows";
      else if (/\bMacintosh\b|\bMac OS X\b/.test(ua)) sys = "macOS";
      else if (/\bLinux\b|\bX11\b/.test(ua)) sys = "Linux";
    }
    PNW.put(browser ? ("ParlorNet Play in " + browser + (ver ? " " + parseInt(ver, 10) : "")).slice(0, 40) : "ParlorNet Play", prog, ps);
    PNW.put(sys, mach, ms);
  }
};
addToLibrary(PnWeb);
