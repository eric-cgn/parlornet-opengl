// ParlorNet Play, the web platform: OpenGL 1.1's core (core/pn_gl.h) over WebGL, as an Emscripten JS library.
// WebGL has no fixed function, so one shader emulates 1.1's: the matrix stacks are kept here, lighting is worked
// out per vertex in the shader as 1.1 does it, with the specular term added before texturing so a texture darkens
// all of the lit color, and the client-side vertex arrays in the WebAssembly memory are copied into a buffer for
// each draw. GL_CLAMP becomes WebGL's CLAMP_TO_EDGE, which gives the same pixels because the core never samples
// past the gutter it leaves round each picture. This is the only code in Play that calls WebGL.

var PnGL = {
  $PNGL: {
    gl: null, U: {}, A: {},
    stacks: null, mode: 0x1700, caps: {}, client: {}, ptr: {}, color: [1, 1, 1, 1], normal: [0, 0, 1],
    lights: null, modelAmb: [0.2, 0.2, 0.2], matSpec: [0, 0, 0], shine: 0, envMode: 0x2100, bound: 0,
    textures: {}, nextTex: 1, streams: {}, istream: null,
    VS: [
      "attribute vec3 aPos; attribute vec3 aNorm; attribute vec4 aCol; attribute vec2 aUV;",
      "uniform mat4 uMV; uniform mat4 uP; uniform mat3 uNM; uniform mat4 uTM; uniform float uLit;",
      "uniform vec3 uAmb; uniform vec3 uL0; uniform vec3 uD0; uniform vec3 uS0; uniform vec3 uL1; uniform vec3 uD1; uniform vec3 uS1;",
      "uniform vec3 uMS; uniform float uShine;",
      "varying vec4 vC; varying vec2 vUV;",
      "vec3 spec(vec3 n, vec3 l, vec3 s) { if (dot(n, l) <= 0.0) return vec3(0.0);",
      "  return s * uMS * pow(max(dot(n, normalize(l + vec3(0.0, 0.0, 1.0))), 0.0), uShine); }",
      "void main() {",
      "  gl_Position = uP * (uMV * vec4(aPos, 1.0)); vUV = (uTM * vec4(aUV, 0.0, 1.0)).xy; vC = aCol;",
      "  if (uLit > 0.5) { vec3 n = normalize(uNM * aNorm);",
      "    vec3 c = aCol.rgb * (uAmb + uD0 * max(dot(n, uL0), 0.0) + uD1 * max(dot(n, uL1), 0.0)) + spec(n, uL0, uS0) + spec(n, uL1, uS1);",
      "    vC = vec4(clamp(c, 0.0, 1.0), aCol.a); } }"].join("\n"),
    FS: [
      "precision mediump float;",
      "uniform sampler2D uTex; uniform float uTexOn; uniform float uDecal; uniform float uTexA;",
      "varying vec4 vC; varying vec2 vUV;",
      "void main() { vec4 c = vC;",
      "  if (uTexOn > 0.5) { vec4 t = texture2D(uTex, vUV); if (uTexA > 0.5) t.rgb = vec3(1.0); c = uDecal > 0.5 ? vec4(mix(c.rgb, t.rgb, t.a), c.a) : c * t; }",
      "  gl_FragColor = c; }"].join("\n"),
    ident: function () { return [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; },
    mul: function (a, b) {
      var o = new Array(16);
      for (var c = 0; c < 4; c++) for (var r = 0; r < 4; r++) {
        var s = 0;
        for (var k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k];
        o[c * 4 + r] = s;
      }
      return o;
    },
    top: function (mode) { var s = PNGL.stacks[mode]; return s[s.length - 1]; },
    setTop: function (m) { var s = PNGL.stacks[PNGL.mode]; s[s.length - 1] = m; },
    mult: function (m) { PNGL.setTop(PNGL.mul(PNGL.top(PNGL.mode), m)); },
    unit: function (v) { var l = Math.hypot(v[0], v[1], v[2]) || 1; return [v[0] / l, v[1] / l, v[2] / l]; },
    normalMat: function (m) {
      var a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
      var A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g, det = a * A + b * B + c * C || 1;
      return new Float32Array([A / det, B / det, C / det, -(b * i - c * h) / det, (a * i - c * g) / det, -(a * h - b * g) / det,
                               (b * f - c * e) / det, -(a * f - c * d) / det, (a * e - b * d) / det]);
    },
    // the canvas's WebGL context and the emulation's shader; throws when the browser has no WebGL
    init: function (cv) {
      var gl = cv.getContext("webgl", {antialias: true, alpha: false, premultipliedAlpha: false, preserveDrawingBuffer: true});
      if (!gl) throw new Error("no WebGL");
      PNGL.gl = gl;
      function sh(type, src) {
        var s = gl.createShader(type); gl.shaderSource(s, src); gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
        return s;
      }
      var p = gl.createProgram();
      gl.attachShader(p, sh(gl.VERTEX_SHADER, PNGL.VS)); gl.attachShader(p, sh(gl.FRAGMENT_SHADER, PNGL.FS));
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
      gl.useProgram(p);
      ["uMV", "uP", "uNM", "uTM", "uLit", "uAmb", "uL0", "uD0", "uS0", "uL1", "uD1", "uS1", "uMS", "uShine", "uTex", "uTexOn", "uDecal", "uTexA"]
        .forEach(function (n) { PNGL.U[n] = gl.getUniformLocation(p, n); });
      ["aPos", "aNorm", "aCol", "aUV"].forEach(function (n) { PNGL.A[n] = gl.getAttribLocation(p, n); });
      gl.uniform1i(PNGL.U.uTex, 0);
      PNGL.stacks = {}; PNGL.stacks[0x1700] = [PNGL.ident()]; PNGL.stacks[0x1701] = [PNGL.ident()]; PNGL.stacks[0x1702] = [PNGL.ident()];
      PNGL.lights = [{pos: [0, 0, 1], amb: [0, 0, 0], diff: [1, 1, 1], spec: [1, 1, 1]}, {pos: [0, 0, 1], amb: [0, 0, 0], diff: [0, 0, 0], spec: [0, 0, 0]}];
      [0x8074, 0x8075, 0x8076, 0x8078].forEach(function (a) { PNGL.streams[a] = gl.createBuffer(); });
      PNGL.istream = gl.createBuffer();
      gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    },
    // a client array, from first to the last vertex count reaches, into that array's own buffer
    attrib: function (loc, cap, p, first, count) {
      var gl = PNGL.gl;
      if (PNGL.client[cap] && p) {
        var stride = p.stride || p.size * 4, start = p.ptr + first * stride, bytes = (count - 1) * stride + p.size * 4;
        gl.bindBuffer(gl.ARRAY_BUFFER, PNGL.streams[cap]);
        gl.bufferData(gl.ARRAY_BUFFER, HEAPU8.subarray(start, start + bytes), gl.STREAM_DRAW);
        gl.vertexAttribPointer(loc, p.size, gl.FLOAT, false, stride, 0);
        gl.enableVertexAttribArray(loc);
        return true;
      }
      gl.disableVertexAttribArray(loc);
      return false;
    },
    // the state into the shader, and the arrays from vertex first, count of them, before a draw
    prepare: function (first, count) {
      var gl = PNGL.gl, U = PNGL.U, A = PNGL.A, mv = PNGL.top(0x1700);
      gl.uniformMatrix4fv(U.uMV, false, new Float32Array(mv));
      gl.uniformMatrix4fv(U.uP, false, new Float32Array(PNGL.top(0x1701)));
      gl.uniformMatrix4fv(U.uTM, false, new Float32Array(PNGL.top(0x1702)));
      gl.uniformMatrix3fv(U.uNM, false, PNGL.normalMat(mv));
      var lit = !!PNGL.caps[0x0B50];
      gl.uniform1f(U.uLit, lit ? 1 : 0);
      if (lit) {
        var on0 = PNGL.caps[0x4000] ? 1 : 0, on1 = PNGL.caps[0x4001] ? 1 : 0, l0 = PNGL.lights[0], l1 = PNGL.lights[1], ma = PNGL.modelAmb;
        gl.uniform3f(U.uAmb, ma[0] + on0 * l0.amb[0] + on1 * l1.amb[0], ma[1] + on0 * l0.amb[1] + on1 * l1.amb[1], ma[2] + on0 * l0.amb[2] + on1 * l1.amb[2]);
        gl.uniform3fv(U.uL0, l0.pos); gl.uniform3fv(U.uD0, l0.diff.map(function (x) { return x * on0; })); gl.uniform3fv(U.uS0, l0.spec.map(function (x) { return x * on0; }));
        gl.uniform3fv(U.uL1, l1.pos); gl.uniform3fv(U.uD1, l1.diff.map(function (x) { return x * on1; })); gl.uniform3fv(U.uS1, l1.spec.map(function (x) { return x * on1; }));
        gl.uniform3fv(U.uMS, PNGL.matSpec); gl.uniform1f(U.uShine, PNGL.shine);
      }
      var t = PNGL.caps[0x0DE1] && PNGL.bound && PNGL.textures[PNGL.bound];
      gl.uniform1f(U.uTexA, t && t.alpha ? 1 : 0); gl.uniform1f(U.uTexOn, t ? 1 : 0); gl.uniform1f(U.uDecal, PNGL.envMode === 0x2101 ? 1 : 0);
      gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, t ? t.t : null);
      PNGL.attrib(A.aPos, 0x8074, PNGL.ptr.vertex, first, count);
      if (!PNGL.attrib(A.aNorm, 0x8075, PNGL.ptr.normal, first, count)) gl.vertexAttrib3f(A.aNorm, PNGL.normal[0], PNGL.normal[1], PNGL.normal[2]);
      if (!PNGL.attrib(A.aUV, 0x8078, PNGL.ptr.texcoord, first, count)) gl.vertexAttrib2f(A.aUV, 0, 0);
      if (!PNGL.attrib(A.aCol, 0x8076, PNGL.ptr.color, first, count)) gl.vertexAttrib4f(A.aCol, PNGL.color[0], PNGL.color[1], PNGL.color[2], PNGL.color[3]);
    },
    glMode: function (m) { var gl = PNGL.gl; return m === 5 ? gl.TRIANGLE_STRIP : m === 6 ? gl.TRIANGLE_FAN : gl.TRIANGLES; },
    cap: function (c) {
      var gl = PNGL.gl;
      return c === 0x0B71 ? gl.DEPTH_TEST : c === 0x0B44 ? gl.CULL_FACE : c === 0x0BE2 ? gl.BLEND : c === 0x0C11 ? gl.SCISSOR_TEST : 0;
    },
    isPow2: function (n) { return n > 0 && n <= 1024 && !(n & (n - 1)); }
  },

  // ---- matrices ----
  // the card's largest texture, and whether the last call that could fail did
  glGetIntegerv__deps: ['$PNGL'],
  glGetIntegerv: function (pname, p) { if (pname === 0x0D33) HEAP32[p >> 2] = PNGL.gl.getParameter(PNGL.gl.MAX_TEXTURE_SIZE); },
  glGetError__deps: ['$PNGL'],
  glGetError: function () { return PNGL.gl.getError(); },
  glMatrixMode__deps: ['$PNGL'],
  glMatrixMode: function (m) { PNGL.mode = m; },
  glLoadIdentity__deps: ['$PNGL'],
  glLoadIdentity: function () { PNGL.setTop(PNGL.ident()); },
  glLoadMatrixf__deps: ['$PNGL'],
  glLoadMatrixf: function (p) { PNGL.setTop(Array.prototype.slice.call(HEAPF32.subarray(p >> 2, (p >> 2) + 16))); },
  glMultMatrixf__deps: ['$PNGL'],
  glMultMatrixf: function (p) { PNGL.mult(Array.prototype.slice.call(HEAPF32.subarray(p >> 2, (p >> 2) + 16))); },
  glPushMatrix__deps: ['$PNGL'],
  glPushMatrix: function () { var s = PNGL.stacks[PNGL.mode]; s.push(s[s.length - 1].slice()); },
  glPopMatrix__deps: ['$PNGL'],
  glPopMatrix: function () { var s = PNGL.stacks[PNGL.mode]; if (s.length > 1) s.pop(); },
  glTranslatef__deps: ['$PNGL'],
  glTranslatef: function (x, y, z) { var m = PNGL.ident(); m[12] = x; m[13] = y; m[14] = z; PNGL.mult(m); },
  glScalef__deps: ['$PNGL'],
  glScalef: function (x, y, z) { var m = PNGL.ident(); m[0] = x; m[5] = y; m[10] = z; PNGL.mult(m); },
  glRotatef__deps: ['$PNGL'],
  glRotatef: function (deg, x, y, z) {
    var v = PNGL.unit([x, y, z]), a = deg * Math.PI / 180, c = Math.cos(a), s = Math.sin(a), t = 1 - c, m = PNGL.ident();
    x = v[0]; y = v[1]; z = v[2];
    m[0] = t * x * x + c; m[1] = t * x * y + s * z; m[2] = t * x * z - s * y;
    m[4] = t * x * y - s * z; m[5] = t * y * y + c; m[6] = t * y * z + s * x;
    m[8] = t * x * z + s * y; m[9] = t * y * z - s * x; m[10] = t * z * z + c;
    PNGL.mult(m);
  },
  glOrtho__deps: ['$PNGL'],
  glOrtho: function (l, r, b, t, n, f) {
    var m = PNGL.ident(); m[0] = 2 / (r - l); m[5] = 2 / (t - b); m[10] = -2 / (f - n);
    m[12] = -(r + l) / (r - l); m[13] = -(t + b) / (t - b); m[14] = -(f + n) / (f - n); PNGL.mult(m);
  },
  glFrustum__deps: ['$PNGL'],
  glFrustum: function (l, r, b, t, n, f) {
    PNGL.mult([2 * n / (r - l), 0, 0, 0, 0, 2 * n / (t - b), 0, 0, (r + l) / (r - l), (t + b) / (t - b), -(f + n) / (f - n), -1, 0, 0, -2 * f * n / (f - n), 0]);
  },
  glViewport__deps: ['$PNGL'],
  glViewport: function (x, y, w, h) { PNGL.gl.viewport(x, y, w, h); },
  // ---- capabilities ----
  glEnable__deps: ['$PNGL'],
  glEnable: function (c) { PNGL.caps[c] = true; var g = PNGL.cap(c); if (g) PNGL.gl.enable(g); },
  glDisable__deps: ['$PNGL'],
  glDisable: function (c) { PNGL.caps[c] = false; var g = PNGL.cap(c); if (g) PNGL.gl.disable(g); },
  glEnableClientState__deps: ['$PNGL'],
  glEnableClientState: function (a) { PNGL.client[a] = true; },
  glDisableClientState__deps: ['$PNGL'],
  glDisableClientState: function (a) { PNGL.client[a] = false; },
  // ---- vertex arrays (float only) ----
  glVertexPointer__deps: ['$PNGL'],
  glVertexPointer: function (size, type, stride, p) { PNGL.ptr.vertex = {size: size, stride: stride, ptr: p}; },
  glNormalPointer__deps: ['$PNGL'],
  glNormalPointer: function (type, stride, p) { PNGL.ptr.normal = {size: 3, stride: stride, ptr: p}; },
  glColorPointer__deps: ['$PNGL'],
  glColorPointer: function (size, type, stride, p) { PNGL.ptr.color = {size: size, stride: stride, ptr: p}; },
  glTexCoordPointer__deps: ['$PNGL'],
  glTexCoordPointer: function (size, type, stride, p) { PNGL.ptr.texcoord = {size: size, stride: stride, ptr: p}; },
  glDrawArrays__deps: ['$PNGL'],
  glDrawArrays: function (m, first, count) {
    if (count <= 0) return;
    PNGL.prepare(first, count);
    PNGL.gl.drawArrays(PNGL.glMode(m), 0, count);
  },
  // indices are unsigned shorts; the vertices they reach, from 0 to the largest, are copied
  glDrawElements__deps: ['$PNGL'],
  glDrawElements: function (m, count, type, p) {
    if (count <= 0) return;
    var gl = PNGL.gl, idx = HEAPU16.subarray(p >> 1, (p >> 1) + count), hi = 0;
    for (var i = 0; i < count; i++) if (idx[i] > hi) hi = idx[i];
    PNGL.prepare(0, hi + 1);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, PNGL.istream);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, idx, gl.STREAM_DRAW);
    gl.drawElements(PNGL.glMode(m), count, gl.UNSIGNED_SHORT, 0);
  },
  glColor4f__deps: ['$PNGL'],
  glColor4f: function (r, g, b, a) { PNGL.color = [r, g, b, a]; },
  glNormal3f__deps: ['$PNGL'],
  glNormal3f: function (x, y, z) { PNGL.normal = [x, y, z]; },
  // ---- lighting: a light's position goes through the modelview of the moment, as in GL ----
  glLightfv__deps: ['$PNGL'],
  glLightfv: function (which, pname, p) {
    var l = PNGL.lights[which - 0x4000], v = HEAPF32.subarray(p >> 2, (p >> 2) + 4);
    if (!l) return;
    if (pname === 0x1203) {
      var m = PNGL.top(0x1700);
      l.pos = PNGL.unit([m[0] * v[0] + m[4] * v[1] + m[8] * v[2], m[1] * v[0] + m[5] * v[1] + m[9] * v[2], m[2] * v[0] + m[6] * v[1] + m[10] * v[2]]);
    } else if (pname === 0x1200) l.amb = [v[0], v[1], v[2]];
    else if (pname === 0x1201) l.diff = [v[0], v[1], v[2]];
    else if (pname === 0x1202) l.spec = [v[0], v[1], v[2]];
  },
  glLightModelfv__deps: ['$PNGL'],
  glLightModelfv: function (pname, p) { if (pname === 0x0B53) { var v = HEAPF32.subarray(p >> 2, (p >> 2) + 3); PNGL.modelAmb = [v[0], v[1], v[2]]; } },
  glMaterialfv__deps: ['$PNGL'],
  glMaterialfv: function (face, pname, p) {
    var v = HEAPF32.subarray(p >> 2, (p >> 2) + 4);
    if (pname === 0x1202) PNGL.matSpec = [v[0], v[1], v[2]];
    else if (pname === 0x1601) PNGL.shine = v[0];
  },
  glMaterialf__deps: ['$PNGL'],
  glMaterialf: function (face, pname, v) { if (pname === 0x1601) PNGL.shine = v; },
  // the current color is the ambient and diffuse material, the one COLOR_MATERIAL mode the backend has
  glColorMaterial: function (face, mode) {},
  // ---- textures: RGBA from the WebAssembly memory, with power-of-two sides up to 1024 ----
  glGenTextures__deps: ['$PNGL'],
  glGenTextures: function (n, p) {
    for (var i = 0; i < n; i++) { var id = PNGL.nextTex++; PNGL.textures[id] = {t: PNGL.gl.createTexture()}; HEAP32[(p >> 2) + i] = id; }
  },
  glDeleteTextures__deps: ['$PNGL'],
  glDeleteTextures: function (n, p) {
    for (var i = 0; i < n; i++) {
      var id = HEAP32[(p >> 2) + i], t = PNGL.textures[id];
      if (t) { PNGL.gl.deleteTexture(t.t); delete PNGL.textures[id]; }
      if (PNGL.bound === id) PNGL.bound = 0;
    }
  },
  glBindTexture__deps: ['$PNGL'],
  glBindTexture: function (target, id) {
    PNGL.bound = id;
    var t = PNGL.textures[id];
    PNGL.gl.bindTexture(PNGL.gl.TEXTURE_2D, t ? t.t : null);
  },
  glTexImage2D__deps: ['$PNGL'],
  glTexImage2D: function (target, level, internal, w, h, border, format, type, p) {
    var gl = PNGL.gl;
    if (!PNGL.isPow2(w) || !PNGL.isPow2(h)) throw new Error("a texture must have sides that are powers of two up to 1024, not " + w + " by " + h);
    var tx = PNGL.textures[PNGL.bound];
    gl.bindTexture(gl.TEXTURE_2D, tx.t);
    // a coverage-only texture (format ALPHA): the text sheets. The shader shows it as white with this alpha.
    tx.alpha = format === 0x1906;
    if (tx.alpha) { gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1); gl.texImage2D(gl.TEXTURE_2D, 0, gl.ALPHA, w, h, 0, gl.ALPHA, gl.UNSIGNED_BYTE, p ? HEAPU8.subarray(p, p + w * h) : null); return; }
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, p ? HEAPU8.subarray(p, p + w * h * 4) : null);
  },
  glTexSubImage2D__deps: ['$PNGL'],
  glTexSubImage2D: function (target, level, x, y, w, h, format, type, p) {
    var gl = PNGL.gl;
    var tx = PNGL.textures[PNGL.bound];
    gl.bindTexture(gl.TEXTURE_2D, tx.t);
    if (tx.alpha) { gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1); gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, w, h, gl.ALPHA, gl.UNSIGNED_BYTE, HEAPU8.subarray(p, p + w * h)); return; }
    gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, w, h, gl.RGBA, gl.UNSIGNED_BYTE, HEAPU8.subarray(p, p + w * h * 4));
  },
  glTexParameteri__deps: ['$PNGL'],
  glTexParameteri: function (target, pname, v) {
    var gl = PNGL.gl, P = {0x2800: gl.TEXTURE_MAG_FILTER, 0x2801: gl.TEXTURE_MIN_FILTER, 0x2802: gl.TEXTURE_WRAP_S, 0x2803: gl.TEXTURE_WRAP_T}[pname];
    if (!P || !PNGL.textures[PNGL.bound]) return;
    gl.bindTexture(gl.TEXTURE_2D, PNGL.textures[PNGL.bound].t);
    gl.texParameteri(gl.TEXTURE_2D, P, v === 0x2601 ? gl.LINEAR : gl.CLAMP_TO_EDGE);      // GL_CLAMP, as above
  },
  glTexEnvi__deps: ['$PNGL'],
  glTexEnvi: function (target, pname, v) { if (pname === 0x2200) PNGL.envMode = v; },
  // ---- blending, depth, culling, the scissor box, clearing ----
  glBlendFunc__deps: ['$PNGL'],
  glBlendFunc: function (s, d) { PNGL.gl.blendFunc(PNGL.gl.SRC_ALPHA, PNGL.gl.ONE_MINUS_SRC_ALPHA); },
  glDepthFunc__deps: ['$PNGL'],
  glDepthFunc: function (f) { PNGL.gl.depthFunc(f === 0x0201 ? PNGL.gl.LESS : PNGL.gl.LEQUAL); },
  glDepthMask__deps: ['$PNGL'],
  glDepthMask: function (on) { PNGL.gl.depthMask(!!on); },
  glCullFace__deps: ['$PNGL'],
  glCullFace: function (f) { PNGL.gl.cullFace(PNGL.gl.BACK); },
  glScissor__deps: ['$PNGL'],
  glScissor: function (x, y, w, h) { PNGL.gl.scissor(x, y, w, h); },
  glClearColor__deps: ['$PNGL'],
  glClearColor: function (r, g, b, a) { PNGL.gl.clearColor(r, g, b, a); },
  glClear__deps: ['$PNGL'],
  glClear: function (bits) {
    var gl = PNGL.gl;
    gl.clear((bits & 0x4000 ? gl.COLOR_BUFFER_BIT : 0) | (bits & 0x0100 ? gl.DEPTH_BUFFER_BIT : 0));
  },
  glColorMask__deps: ['$PNGL'],
  glColorMask: function (r, g, b, a) { PNGL.gl.colorMask(!!r, !!g, !!b, !!a); },
  glFlush__deps: ['$PNGL'],
  glFlush: function () { PNGL.gl.flush(); }
};
addToLibrary(PnGL);
