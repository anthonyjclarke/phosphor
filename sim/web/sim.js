// The simulator page: everything the firmware (phosphor.wasm) reaches outside itself. The firmware draws into the
// canvas and asks about fingers, buttons and tilt; this file is the glass, the hands and the speaker.
// Module is what the Emscripten program (phosphor.js, loaded after this file) looks for; sim/src calls the sim* parts.
'use strict';

const W = 640, H = 172;
const $ = id => document.getElementById(id);
const canvas = $('lcd'), ctx = canvas.getContext('2d'), glass = $('glass'), bar = $('bar');
const image = ctx.createImageData(W, H);
let frames = 0, running = false;

function say(text, live) { $('link').textContent = text; $('link').classList.toggle('live', !!live); }
function stopped(why) {
  running = false;
  glass.classList.remove('live');
  $('note').textContent = 'The firmware stopped (' + why + '). The browser console has the details; Restart starts it again.';
  say('stopped');
}

// ------------------------------------------------------------------------------------------------------- the radio
// Radio.cpp's part: a stream, the beeps, and what the visualizer pages draw from. A station that allows other sites
// to read it (CORS) is analysed for real; one that does not still plays, with meters that only look alive.
const radio = (() => {
  const OFF = 0, CONNECTING = 1, PLAYING = 2, FAILED = 3;  // RadioState
  let el = null, state = OFF, ac = null, analyser = null, level = 0.6, ramp = 0, since = 0;
  let freq = null, wave = null;
  const beat = { last: 0, count: 0, bpm: 120, avg: 0 };

  function context() {
    if (!ac) ac = new (window.AudioContext || window.webkitAudioContext)();
    if (ac.state === 'suspended') ac.resume().catch(() => {});
    return ac;
  }
  const loudness = pct => Math.pow(Math.max(0, Math.min(100, pct)) / 100, 1.5);

  function drop() {
    clearInterval(ramp);
    if (el) { el.onplaying = el.onerror = null; el.pause(); el.removeAttribute('src'); el.load(); }
    el = analyser = null;
  }
  function start(url, cors) {
    drop();
    state = CONNECTING;
    const a = el = new Audio();
    if (cors) a.crossOrigin = 'anonymous';
    a.preload = 'none';
    a.src = url;
    a.volume = level;
    a.onplaying = () => { if (el === a) { state = PLAYING; since = performance.now(); } };
    a.onerror = () => {
      if (el !== a) return;
      if (cors) start(url, false);  // the station does not allow reading: play it without the analyser
      else state = FAILED;
    };
    if (cors) {
      try {
        const node = context().createMediaElementSource(a);
        analyser = ac.createAnalyser();
        analyser.fftSize = 2048;
        analyser.smoothingTimeConstant = 0.6;
        node.connect(analyser);
        analyser.connect(ac.destination);
        freq = new Uint8Array(analyser.frequencyBinCount);
        wave = new Uint8Array(analyser.fftSize);
      } catch (e) { analyser = null; }
    }
    // The browser refuses sound before the first click or key on the page; then the radio reads "failed" as it
    // does for a dead stream, and the next try works.
    a.play().catch(e => { if (el === a && e.name === 'NotAllowedError') state = FAILED; });
  }
  function setVolume(pct, rampMs) {
    level = loudness(pct);
    clearInterval(ramp);
    if (!el) return;
    if (!rampMs) { el.volume = level; return; }
    const t0 = performance.now(), a = el;
    a.volume = 0;
    ramp = setInterval(() => {
      const t = Math.min(1, (performance.now() - t0) / rampMs);
      if (el === a) a.volume = level * t;
      if (t >= 1 || el !== a) clearInterval(ramp);
    }, 50);
  }
  function beep(hz, ms, count, gapMs, pct) {
    let c;
    try { c = context(); } catch (e) { return; }
    for (let k = 0; k < Math.max(1, count); k++) {
      const t0 = c.currentTime + 0.01 + k * (ms + gapMs) / 1000, t1 = t0 + ms / 1000;
      const osc = c.createOscillator(), gain = c.createGain(), peak = 0.3 * loudness(pct);
      osc.frequency.value = hz;
      gain.gain.setValueAtTime(0, t0);
      gain.gain.linearRampToValueAtTime(peak, t0 + 0.004);
      gain.gain.setValueAtTime(peak, Math.max(t0 + 0.004, t1 - 0.006));
      gain.gain.linearRampToValueAtTime(0, t1);
      osc.connect(gain).connect(c.destination);
      osc.start(t0);
      osc.stop(t1 + 0.01);
    }
  }
  // What Radio.cpp works out from the sound, about 23 times a second, in the same units: levels = 14 bands, 0..10 in
  // 3 dB steps with the loudest near the top; trace = 128 samples, -100..100; meter = left, right (0..1, a steady
  // song sits near 0.7), beat on, beats a minute, phase 0..1, beats counted.
  const out = { levels: new Uint8Array(14), trace: new Int8Array(128), meter: new Float32Array(6), at: 0 };
  let refDb = -40, vuRef = 0.05, traceRef = 8;
  function measure(now) {
    const { levels, trace, meter } = out;
    if (analyser) {
      analyser.getByteFrequencyData(freq);
      analyser.getByteTimeDomainData(wave);
      const hzPerBin = ac.sampleRate / analyser.fftSize, db = [];
      const span = (analyser.maxDecibels - analyser.minDecibels) / 255;
      for (let i = 0; i < 14; i++) {  // 60 Hz .. 12 kHz, even steps on a log scale
        const lo = Math.floor(60 * Math.pow(200, i / 14) / hzPerBin), hi = Math.max(lo + 1, Math.floor(60 * Math.pow(200, (i + 1) / 14) / hzPerBin));
        let peak = 0;
        for (let k = lo; k < hi && k < freq.length; k++) if (freq[k] > peak) peak = freq[k];
        db.push(analyser.minDecibels + peak * span);
      }
      const top = Math.max(...db);
      refDb = top > refDb ? top : refDb - 0.08;  // auto gain, as on the board
      for (let i = 0; i < 14; i++) levels[i] = Math.max(0, Math.min(10, Math.round((db[i] - (refDb - 30)) / 3)));

      let sum = 0, tmax = 1;
      for (let i = 0; i < wave.length; i += 4) sum += (wave[i] - 128) * (wave[i] - 128);
      const rms = Math.sqrt(sum / (wave.length / 4)) / 128;
      vuRef = rms > vuRef ? vuRef * 0.9 + rms * 0.1 : Math.max(vuRef * 0.995, 0.001);
      meter[0] = meter[1] = Math.min(1, rms / (vuRef * 1.25));
      for (let i = 0; i < 128; i++) tmax = Math.max(tmax, Math.abs(wave[i * 16] - 128));
      traceRef = tmax > traceRef ? traceRef * 0.7 + tmax * 0.3 : Math.max(traceRef * 0.99, 2);
      for (let i = 0; i < 128; i++) trace[i] = Math.max(-100, Math.min(100, Math.round((wave[i * 16] - 128) * 90 / traceRef)));

      // A beat: the bass jumps clear of its own slow average. The tempo is the average gap between such jumps.
      let bass = 0;
      const bins = Math.max(2, Math.floor(150 / hzPerBin));
      for (let k = 1; k <= bins; k++) bass += freq[k];
      bass /= bins;
      if (bass > beat.avg * 1.25 && bass > 90 && now - beat.last > 270) {
        const gap = now - beat.last;
        if (gap < 1200) beat.bpm += (Math.max(54, Math.min(200, 60000 / gap)) - beat.bpm) * 0.2;
        beat.last = now;
        beat.count++;
      }
      beat.avg += (bass - beat.avg) * 0.05;
      const beats = (now - beat.last) * beat.bpm / 60000;
      meter[2] = now - beat.last < 2500 ? 1 : 0;
      meter[3] = beat.bpm;
      meter[4] = beats - Math.floor(beats);
      meter[5] = beat.count + Math.floor(beats);
      return;
    }
    const t = (now - since) / 1000, beats = t * 2, pulse = Math.exp(-6 * (beats - Math.floor(beats)));  // 120 a minute
    for (let i = 0; i < 14; i++) {
      const v = 0.5 + 0.22 * Math.sin(t * 2.1 + i * 0.9) + 0.18 * Math.sin(t * 5.3 + i * 2.3) + (i < 4 ? 0.3 : 0.1) * pulse - i * 0.02;
      levels[i] = Math.max(0, Math.min(10, Math.round(v * 10)));
    }
    for (let i = 0; i < 128; i++) trace[i] = Math.round(90 * (0.6 + 0.4 * pulse) * Math.sin(i * 0.21 + t * 9) * Math.sin(i * 0.037 + t * 1.3));
    meter[0] = 0.5 + 0.12 * Math.sin(t * 3.1) + 0.25 * pulse;
    meter[1] = 0.5 + 0.12 * Math.sin(t * 2.7 + 1) + 0.25 * pulse;
    meter[2] = 1;
    meter[3] = 120;
    meter[4] = beats - Math.floor(beats);
    meter[5] = Math.floor(beats);
  }
  function meters(levels, trace, meter) {
    const now = performance.now();
    if (now - out.at >= 40) { out.at = now; measure(now); }
    levels.set(out.levels);
    trace.set(out.trace);
    meter.set(out.meter);
  }

  return {
    play(url, pct, rampMs) { level = loudness(pct); start(url, true); if (rampMs) setVolume(pct, rampMs); },
    stop() { drop(); state = OFF; },
    state: () => state,
    volume: setVolume,
    beep, meters,
    unlock() { try { context(); } catch (e) {} },
  };
})();

// ---------------------------------------------------------------------------------------------- the firmware's side
var Module = {
  print: text => console.log(text),          // Serial
  printErr: text => console.warn(text),
  onRuntimeInitialized() { running = true; say('running', true); setTilt(tilt.value); },
  onAbort: what => stopped(String(what).slice(0, 80)),

  // A whole picture is on the glass: RGBA, 640 x 172.
  simPresent(pixels) {
    image.data.set(pixels);
    ctx.putImageData(image, 0, 0);
    glass.classList.add('live');
    frames++;
  },
  // The backlight, 0 (dark) .. 1. The dimmest level is still easy to read on the bar, so it is here too.
  simBacklight(level) {
    canvas.style.opacity = level > 0 ? 1 : 0;
    canvas.style.filter = 'brightness(' + (0.45 + 0.55 * Math.min(1, level)).toFixed(2) + ')';
  },
  simRadio: radio,

  // What the board's HTTP API does for its settings page: 'settings' (read), 'apply' (write, a = the text),
  // 'cmd' (a = name, b = argument), 'settings-page'. Answered on the firmware's loop: { ok, text }.
  simRequests: [],
  simCall(kind, a, b) {
    return new Promise(resolve => Module.simRequests.push({ kind, a, b, resolve }));
  },
};
addEventListener('error', ev => { if (running && /phosphor\.(js|wasm)/.test(ev.filename || '')) stopped(ev.message); });
addEventListener('unhandledrejection', ev => { if (running && ev.reason && /RuntimeError|unreachable|out of bounds/.test(String(ev.reason))) stopped(String(ev.reason)); });
setInterval(() => {
  if (running) say('running · ' + frames + ' fps', true);
  frames = 0;
}, 1000);

const fw = (name, ...args) => { if (running && Module['_' + name]) Module['_' + name](...args); };
for (const type of ['pointerdown', 'keydown']) addEventListener(type, () => radio.unlock(), { capture: true });

// ------------------------------------------------------------------------------------------------------ the finger
let finger = null;
function at(ev) {
  const r = canvas.getBoundingClientRect();
  // the bar may be turned (tilt): undo the turn around the canvas centre
  const a = -tilt.value * Math.PI / 180, cx = r.left + r.width / 2, cy = r.top + r.height / 2;
  const dx = ev.clientX - cx, dy = ev.clientY - cy;
  const x = dx * Math.cos(a) - dy * Math.sin(a), y = dx * Math.sin(a) + dy * Math.cos(a);
  const w = canvas.offsetWidth * shrink, h = canvas.offsetHeight * shrink;
  return { x: Math.max(0, Math.min(W - 1, Math.round((x / w + 0.5) * W))), y: Math.max(0, Math.min(H - 1, Math.round((y / h + 0.5) * H))) };
}
function show(p) {
  const f = $('finger');
  f.style.display = p ? 'block' : 'none';
  if (p) { f.style.left = (p.x / W * 100) + '%'; f.style.top = (p.y / H * 100) + '%'; }
}
function lift() {
  if (!finger) return;
  finger = null;
  fw('sim_touch', 0, 0, 0);
  show(null);
}
canvas.addEventListener('pointerdown', ev => {
  if (finger || (ev.pointerType === 'mouse' && ev.button !== 0)) return;
  ev.preventDefault();
  try { canvas.setPointerCapture(ev.pointerId); } catch (e) {}  // without it the touch still works inside the picture
  finger = { id: ev.pointerId, p: at(ev) };
  fw('sim_touch', 1, finger.p.x, finger.p.y);
  show(finger.p);
});
canvas.addEventListener('pointermove', ev => {
  if (!finger || ev.pointerId !== finger.id) return;
  finger.p = at(ev);
  fw('sim_touch', 1, finger.p.x, finger.p.y);
  show(finger.p);
});
for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
  canvas.addEventListener(type, ev => {
    if (!finger || ev.pointerId !== finger.id) return;
    if (type === 'pointerup') { finger.p = at(ev); fw('sim_touch', 1, finger.p.x, finger.p.y); }
    lift();
  });
}
canvas.addEventListener('contextmenu', ev => ev.preventDefault());

// A swipe from the keyboard: down, a move, up, each on its own touch poll of the firmware (30 ms).
let swiping = false;
function swipe(x0, y0, x1, y1) {
  if (finger || swiping) return;
  swiping = true;
  fw('sim_touch', 1, x0, y0);
  setTimeout(() => fw('sim_touch', 1, x1, y1), 70);
  setTimeout(() => { fw('sim_touch', 0, 0, 0); swiping = false; }, 140);
}
document.addEventListener('keydown', ev => {
  if (ev.target.tagName === 'INPUT' || ev.metaKey || ev.ctrlKey || ev.altKey || $('sheet').open) return;
  const k = ev.key;
  if (k === 'ArrowRight') swipe(420, 86, 220, 86);       // next page = swipe left
  else if (k === 'ArrowLeft') swipe(220, 86, 420, 86);
  else if (k === 'ArrowUp') swipe(320, 130, 320, 50);
  else if (k === 'ArrowDown') swipe(320, 50, 320, 130);
  else if (k === 'Escape' && document.body.classList.contains('full')) full(false);
  else return;
  ev.preventDefault();
});

// ------------------------------------------------------------------------------- the back buttons and the hands
// A button is down for as long as it is held, so a long press (PWR 3 s, BOOT 5 s) is a long press here too.
function wire(id, pwr) {
  const b = $(id);
  let held = false, since = 0, release = 0;
  const set = down => {
    clearTimeout(release);
    if (held === down) return;
    if (!down && performance.now() - since < 120) {  // the firmware takes anything under 30 ms for contact bounce
      release = setTimeout(() => set(false), 120 - (performance.now() - since));
      return;
    }
    held = down;
    since = performance.now();
    b.classList.toggle('held', down);
    fw('sim_button', pwr, down ? 1 : 0);
  };
  b.addEventListener('pointerdown', ev => { try { b.setPointerCapture(ev.pointerId); } catch (e) {} set(true); });
  for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) b.addEventListener(type, () => set(false));
  b.addEventListener('click', ev => {  // from the keyboard: a short press
    if (ev.detail !== 0) return;
    set(true);
    set(false);
  });
}
wire('boot', 0);
wire('pwr', 1);

function nudge(cls) { bar.classList.remove(cls); void bar.offsetWidth; bar.classList.add(cls); }
$('knock').onclick = () => { fw('sim_knock'); nudge('knock'); };
$('shakeit').onclick = () => { fw('sim_shake'); nudge('shake'); };

const tilt = $('tilt');
let shrink = 1;  // the turned bar is drawn smaller, so that it fits the window and the controls stay in reach
function setTilt(v) {
  tilt.value = v;
  $('deg').textContent = tilt.value + '°';
  const rad = tilt.value * Math.PI / 180, sin = Math.abs(Math.sin(rad)), cos = Math.abs(Math.cos(rad));
  const w = bar.offsetWidth, h = bar.offsetHeight;
  const room = Math.max(h, innerHeight - 250);  // what the header and the controls leave
  shrink = +tilt.value ? Math.min(1, room / (w * sin + h * cos), w / (w * cos + h * sin)) : 1;
  bar.style.transform = +tilt.value ? 'rotate(' + tilt.value + 'deg) scale(' + shrink.toFixed(3) + ')' : '';
  $('stage').style.minHeight = +tilt.value ? Math.ceil((w * sin + h * cos) * shrink + 56) + 'px' : '';
  fw('sim_tilt', +tilt.value);
}
tilt.oninput = () => setTilt(tilt.value);
$('level').onclick = () => setTilt(0);
addEventListener('resize', () => { if (+tilt.value) setTilt(tilt.value); });

function full(on) {
  document.body.classList.toggle('full', on);
  if (on && document.documentElement.requestFullscreen) document.documentElement.requestFullscreen().catch(() => {});
  if (!on && document.fullscreenElement) document.exitFullscreen();
  if (on) setTilt(0);
}
$('fs').onclick = () => full(true);
document.addEventListener('fullscreenchange', () => { if (!document.fullscreenElement) document.body.classList.remove('full'); });

// ---------------------------------------------------------------------------------------- settings, restart, erase
// The board serves its settings page itself and the page talks to the board over HTTP. Here the page comes out of
// the firmware the same way and its three requests to the board are answered by the firmware in this window.
function boardApi() {
  const real = window.fetch.bind(window), call = parent.Module.simCall;
  window.fetch = async (url, opt = {}) => {
    if (url === '/api/settings') {
      const r = opt.method === 'POST' ? await call('apply', String(opt.body)) : await call('settings');
      return new Response(opt.method === 'POST' ? (r.ok ? 'OK' : r.text) + '\n' : r.text, { status: r.ok ? 200 : 400 });
    }
    if (url === '/cmd') {
      const b = new URLSearchParams(opt.body), r = await call('cmd', b.get('name'), b.get('arg'));
      return new Response(r.text + '\n', { status: r.ok ? 200 : 400 });
    }
    return real(url, opt);
  };
}
$('settings').onclick = async () => {
  if (!running) return;
  const page = await Module.simCall('settings-page');
  if (!page.ok) return;
  $('sheet-frame').srcdoc = page.text.replace('<head>', '<head><script>(' + boardApi + ')()</' + 'script>');
  $('sheet').showModal();
};
$('sheet-close').onclick = () => $('sheet').close();
$('sheet').addEventListener('close', () => { $('sheet-frame').srcdoc = ''; });

$('restart').onclick = () => location.reload();
$('wipe').onclick = () => {
  if (!confirm('Erase everything the simulated board has saved (settings, stations, theme, scores)?')) return;
  try {
    for (let i = localStorage.length - 1; i >= 0; i--) {
      const k = localStorage.key(i);
      if (k.startsWith('phosphor/')) localStorage.removeItem(k);
    }
  } catch (e) {}
  location.reload();
};
