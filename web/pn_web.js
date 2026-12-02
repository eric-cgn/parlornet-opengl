// ParlorNet Play, the web platform: everything in core/platform.h that a browser does, as an Emscripten JS library.
// The canvas and its input, the clock, the WebSocket to the Play extension, storage, sound, full screen, the
// hidden text input, the sign-in form for password managers, what screen readers hear, the glyphs and the
// address. The drawing is in pn_gl.js.

var PnWeb = {
  $PNW__deps: ['$PNGL', '$stringToUTF8', '$UTF8ToString', '$lengthBytesUTF8'],
  $PNW: {
    cv: null, ws: null, open: false, live: null, input: null, cred: null, credEls: [], timers: {}, raf: 0, at: 0, audio: null,
    // the C strings the core gets are made here: malloc'd, given to the core, freed after the call
    withStr: function (s, fn) {
      var n = lengthBytesUTF8(s) + 1, p = _malloc(n);
      stringToUTF8(s, p, n);
      try { return fn(p, n - 1); } finally { _free(p); }
    },
    put: function (s, out, size) { if (size > 0) stringToUTF8(s, out, size); },
    // what the page keeps: localStorage, and in memory for the visit where the browser refuses it (a private window)
    mem: {},
    stored: function (k) {
      try { return localStorage.getItem("pn-" + k); } catch (e) { return Object.prototype.hasOwnProperty.call(PNW.mem, k) ? PNW.mem[k] : null; }
    },
    store: function (k, v) {
      if (v === null) delete PNW.mem[k]; else PNW.mem[k] = v;
      try { if (v !== null) localStorage.setItem("pn-" + k, v); else localStorage.removeItem("pn-" + k); } catch (e) { /* private mode */ }
    },
    // The Rummy Tile layouts kept before the core listed the recent tables (pn-rtlayout.recent) were never deleted. Eight of them stay,
    // listed as the newest, and the rest go. Once the list is there, the core keeps it.
    trimLayouts: function () {
      try {
        if (localStorage.getItem("pn-rtlayout.recent") !== null) return;
        var old = [], i, k, p = "pn-rtlayout:";
        for (i = 0; i < localStorage.length; i++) { k = localStorage.key(i); if (k && k.indexOf(p) === 0) old.push(k); }
        if (!old.length) return;
        old.slice(0, Math.max(0, old.length - 8)).forEach(function (x) { localStorage.removeItem(x); });
        localStorage.setItem("pn-rtlayout.recent", old.slice(-8).map(function (x) { return x.slice(p.length); }).join(","));
      } catch (e) { /* no storage */ }
    },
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
      // the link for screen reader users, first on the page, goes to the server's web site, whose address the server
      // put in the page; without one it keeps the href it has in the page, /welcome.htm on this host
      var skip = document.getElementById("pn-skip"), classic = PNW.meta("pn-classic");
      if (skip && classic) skip.href = classic + "welcome.htm";
      // the link to the plain web pages goes to the server's web site, whose address the server put in the page
      Array.prototype.forEach.call(document.getElementsByClassName("pn-plain"), function (a) {
        var base = PNW.meta("pn-classic");
        if (base) a.href = base + "welcome.htm"; else a.hidden = true;
      });
      PNW.trimLayouts();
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
          var b = cv.getBoundingClientRect(), now = performance.now();
          // the core reads the clock while it handles the event, and a slow frame can come between the event and its
          // handling, so it gets the time the event happened. That keeps a finger that is still moving from looking
          // as if it had rested before it let go.
          PNW.at = e.timeStamp > 0 && e.timeStamp <= now ? e.timeStamp : now;
          try { _pn_pointer(i + 1, e.clientX - b.left, e.clientY - b.top, e.pointerId, e.pointerType === "mouse" ? 0 : 1, PNW.mods(e)); }
          finally { PNW.at = 0; }
          // a phone's keyboard opens only for a focus made while the tap is handled: the core has just opened the
          // text input for a field that was tapped, so it takes the focus now
          if (i === 2 && PNW.textOn && PNW.input && document.activeElement !== PNW.input) PNW.input.focus({preventScroll: true});
        });
      });
      cv.addEventListener("wheel", function (e) {
        var b = cv.getBoundingClientRect(), k = e.deltaMode === 1 ? 16 : e.deltaMode === 2 ? b.height : 1;
        _pn_wheel(e.clientX - b.left, e.clientY - b.top, e.deltaX * k, e.deltaY * k, PNW.mods(e));
        e.preventDefault();
      }, {passive: false});
      document.addEventListener("keydown", function (e) {
        if (PNW.cred && PNW.cred.contains(e.target)) return;      // the sign-in form's own keys
        if (PNW.mirror && PNW.mirror.contains(e.target)) return;  // a screen reader's copy of the widgets acts by itself
        var k = PNW.key(e), intext = e.target === PNW.input ? 1 : 0;
        if (!k || e.isComposing) return;
        if (_pn_key(k, PNW.mods(e), intext)) e.preventDefault();
      });
      if (window.ResizeObserver) new ResizeObserver(function () { _pn_resize(); }).observe(cv);
      // a phone's keyboard covers the lower part of the page without resizing it: the canvas follows the part that is
      // left, so the chat line stays above the keyboard and the board is not pushed off
      if (window.visualViewport) {
        var vv = window.visualViewport, fit = function () {
          var keys = window.innerHeight - vv.height > 120;
          cv.style.height = keys ? vv.height + "px" : "";
          cv.style.top = keys ? vv.offsetTop + "px" : "";
          if (keys) window.scrollTo(0, 0);
          _pn_resize();
        };
        vv.addEventListener("resize", fit);
        vv.addEventListener("scroll", fit);
      }
      window.addEventListener("resize", function () { _pn_resize(); });
      document.addEventListener("visibilitychange", function () { _pn_visible(document.hidden ? 0 : 1); });
      window.addEventListener("hashchange", function () { _pn_route(); });
      ["fullscreenchange", "webkitfullscreenchange"].forEach(function (ev) {
        document.addEventListener(ev, function () { _pn_resize(); });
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
    // what this browser can do about full screen: api (the Fullscreen API on the page), standalone (installed, no browser
    // bars) and note (an iPhone or iPad that can only get there from the Home Screen)
    fsInfo: function () {
      var d = document, el = d.documentElement, ua = navigator.userAgent || "";
      var api = !!((el.requestFullscreen || el.webkitRequestFullscreen) && (d.fullscreenEnabled || d.webkitFullscreenEnabled));
      var standalone = !!(navigator.standalone || (window.matchMedia && (matchMedia("(display-mode: standalone)").matches || matchMedia("(display-mode: fullscreen)").matches)));
      var ios = /iPhone|iPad|iPod/.test(ua) || (/Macintosh/.test(ua) && navigator.maxTouchPoints > 1);
      return {api: api && !standalone, standalone: standalone, note: ios && !api && !standalone};
    },
    meta: function (n) { var m = document.querySelector('meta[name="' + n + '"]'); return m ? m.content : ""; },
    isIOS: function () { return /iPhone|iPad|iPod/.test(navigator.userAgent) || (/Macintosh/.test(navigator.userAgent) && navigator.maxTouchPoints > 1); },
    pushOK: function () { return !!(PNW.meta("pn-push") && "serviceWorker" in navigator && window.PushManager && window.Notification); },
    pushSub: function () {
      if (!PNW.pushOK()) return Promise.resolve(null);
      return navigator.serviceWorker.getRegistration("./").then(function (reg) { return reg ? reg.pushManager.getSubscription() : null; });
    },
    // 0 not offered here, 1 off, 2 on, 3 blocked, 4 needs Play on the Home Screen
    pushState: function () {
      if (!PNW.pushOK()) return Promise.resolve(PNW.meta("pn-push") && PNW.isIOS() && !navigator.standalone ? 4 : 0);
      return PNW.pushSub().then(function (sub) { return sub ? 2 : Notification.permission === "denied" ? 3 : 1; }, function () { return 1; });
    },
    keyBytes: function (b64) {
      var s = atob(b64.replace(/-/g, "+").replace(/_/g, "/") + "===".slice((b64.length + 3) % 4)), out = new Uint8Array(s.length);
      for (var i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
      return out;
    },
    subFields: function (sub, kinds) {
      var j = sub.toJSON();
      return {op: "on", endpoint: j.endpoint, p256dh: j.keys.p256dh, auth: j.keys.auth, kinds: kinds};
    },
    pushPost: function (fields) {
      var body = Object.keys(fields).map(function (k) { return k + "=" + encodeURIComponent(fields[k]); }).join("&");
      return fetch("/play/push", {method: "POST", credentials: "same-origin", body: body,
                                  headers: {"Content-Type": "application/x-www-form-urlencoded"}}).then(function (r) {
        return r.json().catch(function () { return {}; }).then(function (j) {
          if (!r.ok) throw new Error(j.error || "The server did not take that.");
          return j;
        });
      });
    }
  },

  pn_web_start__deps: ['$PNW'],
  pn_web_start: function () { PNW.start(); },
  pf_has__deps: ['$PNW'],
  pf_has: function (f) {
    var have = 0x01 | 0x04 | 0x08 | 0x20 | 0x40 | 0x80;    // the sign-in form, the address, the session, links, files
    if (PNW.fsInfo().api) have |= 0x10;                // full screen, where the browser has it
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
  pf_now_ms__deps: ['$PNW'],
  pf_now_ms: function () { return PNW.at || performance.now(); },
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
    var v = PNW.stored(UTF8ToString(k));
    if (v === null) return -1;
    PNW.put(v, out, size);
    return lengthBytesUTF8(v);
  },
  pf_store_set__deps: ['$PNW'],
  pf_store_set: function (k, v) { PNW.store(UTF8ToString(k), v ? UTF8ToString(v) : null); },
  pf_sound__deps: ['$PNW'],
  pf_sound: function (k) { PNW.sound(k); },
  // ---- full screen: the page, through the Fullscreen API where the browser has it ----
  // Desktop browsers, Android's Chrome and Firefox, and Safari on an iPad have it (Safari's with the webkit prefix). Safari on
  // an iPhone has it for video only, so the page cannot go full screen there, and an installed Home Screen web app has no
  // browser bars to hide. fsInfo says which of the three this is.
  pf_fullscreen__deps: ['$PNW'],
  pf_fullscreen: function (on) {
    var d = document, el = d.documentElement, fe = d.fullscreenElement || d.webkitFullscreenElement;
    if (on) {
      var rq = el.requestFullscreen || el.webkitRequestFullscreen;
      if (rq && !fe) { try { var p = rq.call(el, {navigationUI: "hide"}); if (p && p.catch) p.catch(function () {}); } catch (e) { /* */ } }
    } else if (fe) (d.exitFullscreen || d.webkitExitFullscreen).call(d);
    setTimeout(function () { _pn_resize(); }, 60);
  },
  pf_is_fullscreen: function () { return (document.fullscreenElement || document.webkitFullscreenElement) ? 1 : 0; },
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
    inp.type = kind === 1 ? "email" : kind === 2 ? "password" : "text";
    inp.setAttribute("inputmode", kind === 1 ? "email" : "text");
    inp.setAttribute("aria-label", UTF8ToString(label));
    inp.setAttribute("enterkeyhint", kind === 3 ? "send" : "go");
    inp.maxLength = max > 0 ? max : 524288;
    inp.value = UTF8ToString(v);
    var cr = PNW.cv.getBoundingClientRect(), s = inp.style;
    s.left = (cr.left + x) + "px"; s.top = (cr.top + y) + "px"; s.width = w + "px"; s.height = h + "px";
    inp.focus({preventScroll: true});
    try { inp.setSelectionRange(inp.value.length, inp.value.length); } catch (e) { /* */ }
  },
  pf_text_place__deps: ['$PNW'],
  pf_text_place: function (x, y, w, h) {
    if (!PNW.input) return;
    var cr = PNW.cv.getBoundingClientRect(), s = PNW.input.style;
    s.left = (cr.left + x) + "px"; s.top = (cr.top + y) + "px"; s.width = w + "px"; s.height = h + "px";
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
  // the canvas's name is what the screen shows, then the one sentence that points to the accessible version
  pf_label: function (t) { var s = UTF8ToString(t) + " The plain web pages are the accessible version."; if (PNW.cv.getAttribute("aria-label") !== s) PNW.cv.setAttribute("aria-label", s); },
  // ---- the glyphs: drawn once with the browser's own fonts into an 8-bit coverage image in the core's memory ----
  pf_glyphs__deps: ['$PNW'],
  pf_glyphs: function (px, face, weight, codes, count, mask, w, maxh, cell, xs, ys, cws, advs) {
    var family = face === 2 ? "\"SF Mono\", Menlo, Consolas, \"DejaVu Sans Mono\", \"Liberation Mono\", \"Courier New\", monospace"
                : face === 1 ? "\"Iowan Old Style\", \"Palatino Linotype\", Palatino, \"Book Antiqua\", Georgia, serif"
                            : "\"Avenir Next\", \"Segoe UI\", \"Helvetica Neue\", Helvetica, Arial, sans-serif";
    var c = document.createElement("canvas"), font = weight + " " + px + "px " + family;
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
    var f = document.createElement("form"), user = document.createElement("input"), pass = document.createElement("input"), b = document.createElement("button"), stay = null, box = null;
    f.className = "pn-cred"; f.method = "post"; f.action = "#";
    // the standard attributes that password managers on iOS and Android look for, and that keep the keyboard from changing what is typed
    user.name = "username"; user.id = "pn-cred-name"; user.type = "text"; user.setAttribute("autocomplete", "username");
    user.setAttribute("autocapitalize", "off"); user.setAttribute("autocorrect", "off"); user.setAttribute("spellcheck", "false");
    user.setAttribute("enterkeyhint", "next"); user.setAttribute("inputmode", "text"); user.maxLength = 12;
    user.setAttribute("aria-label", "Name"); user.value = UTF8ToString(name);
    pass.type = "password"; pass.name = "password"; pass.maxLength = 28; pass.id = "pn-cred-secret"; pass.setAttribute("aria-label", UTF8ToString(label));
    pass.setAttribute("autocomplete", kind === 2 ? "new-password" : kind === 1 || kind === 4 ? "current-password" : "one-time-code");
    pass.setAttribute("autocapitalize", "off"); pass.setAttribute("autocorrect", "off"); pass.setAttribute("spellcheck", "false");
    pass.setAttribute("enterkeyhint", "go");
    b.type = "submit"; b.id = "pn-cred-submit"; b.textContent = UTF8ToString(button);
    f.appendChild(user); f.appendChild(pass);
    if (kind === 1) {
      // Stay signed in: a real labeled check box, after the password and before the button, as the keyboard and the managers go
      stay = document.createElement("label"); box = document.createElement("input");
      var text = document.createElement("span");
      stay.className = "pn-cred-stay"; box.type = "checkbox"; box.name = "remember"; box.id = "pn-cred-stay"; box.value = "1";
      box.checked = PNW.stored("stay") !== "off";      // checked until the player has cleared it
      text.textContent = "Stay signed in";
      stay.appendChild(box); stay.appendChild(text);
      box.addEventListener("change", function () { _pn_cred_stay(box.checked ? 1 : 0); });
      f.appendChild(stay);
    }
    f.appendChild(b);
    PNW.credEls = [user, pass, b, stay];
    if (kind !== 1) { user.className = "pn-cred-hidden"; user.tabIndex = -1; }
    f.addEventListener("submit", function (e) {
      e.preventDefault();
      // the values are read here, whatever events a manager's fill did or did not send, and the box as it stands now
      if (box) _pn_cred_stay(box.checked ? 1 : 0);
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
    var e = PNW.credEls[field];
    if (!e) return;
    // the canvas is not always at the page's corner: a phone's keyboard moves it, and so do its safe areas
    var cr = PNW.cv.getBoundingClientRect(), s = e.style;
    s.left = (cr.left + x) + "px"; s.top = (cr.top + y) + "px"; s.width = w + "px"; s.height = h + "px";
  },
  pf_cred_close__deps: ['$PNW'],
  pf_cred_close: function () {
    if (!PNW.cred) return;
    var had = PNW.cred.contains(document.activeElement);
    PNW.cred.remove(); PNW.cred = null; PNW.credEls = [];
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
  // ---- the Play extension's session cookie, so a reload resumes (SESSION) ----
  pf_session_keep: function (h) {
    fetch("/play/session", {method: "POST", credentials: "same-origin", body: "h=" + encodeURIComponent(UTF8ToString(h)),
                            headers: {"Content-Type": "application/x-www-form-urlencoded"}}).catch(function () {});
  },
  // The sign-out shows at once, whatever the server answers. The request that clears the cookies is sent again once, a second
  // later, when it fails or the server refuses it, so a short loss of the network does not leave the cookies behind.
  pf_session_forget: function () {
    function out(again) {
      fetch("/play/session", {method: "POST", credentials: "same-origin", body: "out=1", keepalive: true,
                              headers: {"Content-Type": "application/x-www-form-urlencoded"}})
        .then(function (r) { if (!r.ok) throw new Error("refused"); })
        .catch(function () { if (again) setTimeout(function () { out(false); }, 1000); });
    }
    out(true);
  },
  // ---- notifications: a push subscription for this browser, through the service worker (sw.js), told to the Play
  // extension at /play/push; its VAPID key is in the page's meta pn-push ----
  pf_push_state__deps: ['$PNW'],
  pf_push_state: function () {
    PNW.pushState().then(function (st) {
      // a subscription this browser holds is told to the server again after signing in, in case it dropped it
      if (st === 2 && !PNW.pushSynced) { PNW.pushSynced = true; PNW.pushSub().then(function (sub) { if (sub) PNW.pushPost(PNW.subFields(sub, "")).catch(function () {}); }); }
      _pn_push_state(st, 0);
    });
  },
  pf_push_on__deps: ['$PNW'],
  pf_push_on: function (k) {
    var kinds = UTF8ToString(k), N = window.Notification;
    // the permission is asked first, straight from the press: Safari asks only in answer to one
    var asked = N.permission === "granted" ? Promise.resolve("granted") :
      new Promise(function (resolve) { var r = N.requestPermission(resolve); if (r && r.then) r.then(resolve); });
    asked.then(function (perm) {
      if (perm !== "granted") throw new Error(perm === "denied" ? "Notifications are blocked for this site in the browser's settings." : "Notifications were not allowed.");
      return navigator.serviceWorker.register("sw.js").then(function () { return navigator.serviceWorker.ready; });
    }).then(function (reg) {
      return reg.pushManager.getSubscription().then(function (sub) {
        return sub || reg.pushManager.subscribe({userVisibleOnly: true, applicationServerKey: PNW.keyBytes(PNW.meta("pn-push"))});
      });
    }).then(function (sub) { return PNW.pushPost(PNW.subFields(sub, kinds)); })
      .then(function () { _pn_push_state(2, 0); },
            function (e) { PNW.withStr(String(e && e.message || "The browser did not allow that."), function (p) { _pn_push_error(p); }); });
  },
  pf_push_off__deps: ['$PNW'],
  pf_push_off: function () {
    PNW.pushSub().then(function (sub) {
      if (!sub) return null;
      var endpoint = sub.endpoint;
      return sub.unsubscribe().catch(function () {}).then(function () { return PNW.pushPost({op: "off", endpoint: endpoint}); });
    }).then(function () { _pn_push_state(1, 0); },
            function (e) { PNW.withStr(String(e && e.message || "That did not work."), function (p) { _pn_push_error(p); }); });
  },
  pf_push_kinds__deps: ['$PNW'],
  pf_push_kinds: function (k) { PNW.pushPost({op: "kinds", kinds: UTF8ToString(k)}).catch(function () {}); },
  // ---- what screen readers can reach: a hidden copy of the widgets, kept in the order they are drawn ----
  pf_mirror__deps: ['$PNW'],
  pf_mirror: function (p) {
    var box = PNW.mirror, lines = UTF8ToString(p).split("\n"), seen = {}, at = 0;
    if (!box) {
      box = PNW.mirror = document.createElement("div");
      box.id = "pn-mirror"; box.className = "pn-sr"; box.setAttribute("aria-label", "ParlorNet Play");
      document.body.appendChild(box);
      PNW.mirrored = {};
    }
    lines.forEach(function (l) {
      var m = /^(\d+) (\w) (.*)$/.exec(l);
      if (!m) return;
      var id = m[1], kind = m[2], label = m[3], e = PNW.mirrored[id];
      if (!e || e.getAttribute("data-k") !== kind) {
        if (e) e.remove();
        e = document.createElement(kind === "g" || kind === "t" ? "div" : "button");
        e.tabIndex = -1;
        e.setAttribute("data-k", kind);
        if (kind === "g") e.setAttribute("role", "application");
        else if (kind === "t") { e.setAttribute("role", "document"); e.tabIndex = 0; }
        else if (kind === "l") e.setAttribute("role", "link");
        else if (kind === "c" || kind === "C") e.setAttribute("role", "checkbox");
        else if (kind === "f") e.setAttribute("role", "textbox");
        else if (kind === "s") e.setAttribute("role", "slider");
        e.addEventListener("focus", function () { _pn_mirror(+id, 0); });
        e.addEventListener("click", function (ev) { ev.preventDefault(); _pn_mirror(+id, 1); });
        PNW.mirrored[id] = e;
      }
      if (kind === "c" || kind === "C") e.setAttribute("aria-checked", kind === "C" ? "true" : "false");
      if (kind === "g" || kind === "f" || kind === "s") e.setAttribute("aria-label", label);
      else if (e.textContent !== label) e.textContent = label;
      if (box.children[at] !== e) box.insertBefore(e, box.children[at] || null);
      seen[id] = 1; at++;
    });
    Object.keys(PNW.mirrored).forEach(function (id) { if (!seen[id]) { PNW.mirrored[id].remove(); delete PNW.mirrored[id]; } });
  },
  pf_cursor__deps: ['$PNW'],
  pf_cursor: function (k) {
    PNW.cv.style.cursor = ["default", "pointer", "grab", "grabbing", "crosshair", "text"][k] || "default";
  },
  // ---- what the page was told: the classic pages' address (meta pn-classic), the terms page's (pn-terms), and less motion ----
  pf_param__deps: ['$PNW'],
  pf_param: function (n, out, size) {
    var name = UTF8ToString(n), v = null;
    if (name === "classic") v = PNW.meta("pn-classic") || null;
    else if (name === "terms") v = PNW.meta("pn-terms") || null;
    else if (name === "host") v = location.hostname || null;
    else if (name === "stats") v = /[?&]stats\b/.test(location.search) ? "1" : null;
    else if (name === "detail") { var dm = /[?&]detail=(low|high)\b/.exec(location.search); v = dm ? dm[1] : null; }
    // large textures and Stay signed in start on in the browser, until the player chooses ("?large=off" is for the tests)
    else if (name === "large") v = /[?&]large=off\b/.test(location.search) ? null : "on";
    else if (name === "stay") v = "on";
    else if (name === "keep") v = /[?&]keep=0\b/.test(location.search) ? null : "1";
    else if (name === "homescreen") v = PNW.fsInfo().note ? "1" : null;
    else if (name === "motion") v = window.matchMedia && matchMedia("(prefers-reduced-motion: reduce)").matches ? "reduce" : null;
    if (v === null) return -1;
    PNW.put(v, out, size);
    return lengthBytesUTF8(v);
  },
  // ---- the parlor's files beside the program, such as its color presets ----
  pf_fetch__deps: ['$PNW'],
  pf_fetch: function (id, p) {
    var path = UTF8ToString(p);
    fetch(path, {credentials: "same-origin"}).then(function (r) { if (!r.ok) throw new Error(); return r.text(); })
      .then(function (t) { PNW.withStr(t, function (q, n) { _pn_fetched(id, q, n); }); },
            function () { _pn_fetched(id, 0, -1); });
  },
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
