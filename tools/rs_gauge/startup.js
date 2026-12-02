  // ---------------------------------------------------------------- wake and welcome animations
  // Not features of the original gauge. Every frame is computed from the time t alone (like the autoplay
  // timeline), so both can be paused, scrubbed and survive dropped frames.
  // WAKE (ignition off -> on, or the Wake button; ?wake=1.2): the grey ignition-off gauge is already there.
  //  0.00-1.05  scan: a glowing line runs the rail from 0 to 8; behind it the gauge turns white, ahead of it
  //             it stays grey; the white dots fade in
  //  1.00-1.30  red zone ignites
  //  1.25-2.05  rpm bar sweeps to 8000 (shift lights, flash); speed stays 0 and hidden
  //  2.05-2.95  the bar falls back to idle
  //  2.80-3.40  gear turns white, divider opens, 0 km/h, mode and READY appear; shift marks come back
  // WELCOME (Welcome button; ?welcome=1.2, ?start= also works): from a black screen to the grey gauge, then the wake.
  //  0.00-0.50  dot grid fades in          0.15-0.75  hairlines grow out of the rail's knee
  //  0.30       corner label               0.50-1.80  the outline is traced as a line, then fills grey
  //  0.70-2.45  system check, one line at a time, OK in green, progress bar, READY
  //  2.55-3.10  boot layers fade, the wake follows
  const SU = { T: 3.4, idle: 0.9, B: 3.1 };
  const clamp01 = (x) => Math.max(0, Math.min(1, x));
  const ease = (x) => { x = clamp01(x); return x < 0.5 ? 4 * x * x * x : 1 - Math.pow(-2 * x + 2, 3) / 2; };
  const easeOut = (x) => 1 - Math.pow(1 - clamp01(x), 3);
  const SUN = CFG.pos.length - 1;
  function suPose(r) {
    const f = Math.max(0, Math.min(SUN, r * 100)), i = Math.min(SUN - 1, Math.floor(f)), u = f - i;
    const a = CFG.pos[i], b = CFG.pos[i + 1];
    return a.slice(0, 3).map((v, k) => v + (b[k] - v) * u);
  }
  const suTf = (r) => { const p = suPose(Math.min(8, r)); return `translate(${p[0].toFixed(2)},${p[1].toFixed(2)}) rotate(${p[2].toFixed(2)}) translate(${(Math.max(0, r - 8) * 60).toFixed(1)},0)`; };
  const op = (id, v) => { const e = $(id); if (e) e.setAttribute('opacity', v.toFixed(3)); };
  const vis = (id, on) => $(id).setAttribute('visibility', on ? 'visible' : 'hidden');
  const SHOW_ALL = 'translate(1500,0)', SHOW_NONE = 'translate(-1500,0)';   // reveal clip parked right / left
  let suActive = false, suPlay = null;
  function suRpm(t) {
    if (t < 1.25) return 0;
    if (t < 2.05) return 8.0 * easeOut((t - 1.25) / 0.8);
    if (t < 2.95) return 8.0 + (SU.idle - 8.0) * ease((t - 2.05) / 0.9);
    return SU.idle;
  }
  function setRpm(r) { $('rpm').value = Math.round(r * 1000); $('rpm').dispatchEvent(new Event('input')); }
  // the readout as it is with the ignition off: only the gear, in the off ink
  function roOff() { RO.show($('ro').checked); RO.update({ style: $('rostyle').value, speed: 0, gear: $('gear').value, mode: '', ign: false }); SM.reset(); SM.update({ on: false, rpm: 0, clutch: false, kmh: 0, gear: '' }); }
  function wakeAt(t) {
    suActive = t < SU.T;
    vis('boot', false);
    // scan: white behind it (reveal clip), grey ahead of it (the complementary clip on the off gauge)
    const r = 8.6 * ease(t / 1.05), scanning = t < 1.05;
    $('revealp').setAttribute('transform', scanning ? suTf(r) : SHOW_ALL);
    $('offp').setAttribute('transform', suTf(r));
    vis('offgauge', scanning); op('offgauge', 1);
    vis('scan', t > 0.02 && t < 1.12);
    $('scan').setAttribute('transform', suTf(r));
    op('scan', t < 0.9 ? 1 : clamp01((1.12 - t) / 0.22));
    op('dotfield', clamp01((t - 0.25) / 0.8));
    // red zone ignites: fades in with a brief over-bright glow
    op('redzone', clamp01((t - 1.0) / 0.3));
    $('redzone').setAttribute('filter', t > 1.0 && t < 1.45 ? 'url(#glow)' : '');
    // rpm sweep (the tach layers follow the rpm slider: bar, shift lights, flash); speed stays 0
    setRpm(suRpm(t));
    $('spd').value = 0; $('clutch').checked = false;
    // readout: ignition-off look until 2.8 s, then the gear turns white and the rest opens
    if (t < 2.8) { roOff(); op('ro-gear', 1); }
    else {
      ro();
      const k = easeOut((t - 2.8) / 0.45);
      $('ro-div').setAttribute('transform', `translate(${CFG_RO.cx},0) scale(${k.toFixed(3)},1) translate(${-CFG_RO.cx},0)`);
      op('ro-speed', clamp01((t - 2.9) / 0.35)); op('ro-kmh', clamp01((t - 2.95) / 0.35));
      op('ro-mode', clamp01((t - 3.0) / 0.35));
    }
    op('st-on', clamp01((t - 3.0) / 0.4));
    if (!suActive) wakeEnd();
  }
  function wakeEnd() {
    suActive = false;
    $('revealp').setAttribute('transform', SHOW_ALL); vis('scan', false); vis('offgauge', false); vis('boot', false);
    $('redzone').setAttribute('filter', '');
    ['dotfield', 'redzone', 'ro-speed', 'ro-kmh', 'ro-gear', 'ro-mode', 'st-on'].forEach((id) => op(id, 1));
    $('ro-div').removeAttribute('transform');
    setRpm(SU.idle); ro();
  }
  // ---- start: boot layers
  const trace = ['tr-rail', 'tr-thin', 'tr-thick'].map((id) => { const e = $(id); const L = e.getTotalLength(); e.setAttribute('stroke-dasharray', `${L.toFixed(1)} ${L.toFixed(1)}`); return [e, L]; });
  const [KX, KY] = BOOT.knee;
  function bootAt(t) {
    suActive = true;
    vis('boot', true); vis('scan', false);
    $('revealp').setAttribute('transform', SHOW_NONE);          // the white gauge waits
    $('offp').setAttribute('transform', SHOW_NONE);             // the grey gauge shows whole, fading in
    const fill = easeOut((t - 1.45) / 0.55);
    vis('offgauge', fill > 0); op('offgauge', fill);
    op('redzone', 0); setRpm(0); $('spd').value = 0; $('clutch').checked = false;
    roOff(); op('ro-gear', fill);
    const out = clamp01((SU.B - t) / 0.55);                      // everything of the boot fades at the end
    op('bt-grid', Math.min(clamp01(t / 0.5), out));
    const g = easeOut((t - 0.15) / 0.6);
    $('bt-h').setAttribute('transform', `translate(${KX},${KY}) scale(${g.toFixed(3)},1) translate(${-KX},${-KY})`);
    $('bt-d').setAttribute('transform', `translate(${KX},${KY}) rotate(${BOOT.ang}) scale(${g.toFixed(3)},1) rotate(${-BOOT.ang}) translate(${-KX},${-KY})`);
    op('bt-hair', out * (1 - 0.5 * fill));
    trace.forEach(([e, L], i) => {
      const p = ease((t - 0.5 - i * 0.15) / 1.0);
      e.setAttribute('stroke-dashoffset', (L * (1 - p)).toFixed(1));
      e.setAttribute('opacity', p > 0 ? (1 - 0.85 * clamp01((t - 1.6) / 0.5)).toFixed(3) : '0');
    });
    op('bt-corner', Math.min(clamp01((t - 0.3) / 0.35), out));
    for (let i = 0; i < BOOT.n; i++) {
      const t0 = 0.7 + i * 0.26;
      op('bt-l' + i, clamp01((t - t0) / 0.12));
      op('bt-v' + i, clamp01((t - t0 - 0.18) / 0.06));
    }
    const done = clamp01((t - 0.7) / (0.26 * BOOT.n + 0.2));
    $('bt-bar').setAttribute('width', (BOOT.w * easeOut(done) ).toFixed(1));
    const rdy = t > 2.45;
    op('bt-wait', rdy ? 0 : 1); op('bt-rdy', rdy ? 1 : 0);
    op('bt-log', out);
    op('st-on', 0);
  }
  function startAt(t) {
    if (t < SU.B) bootAt(t);
    else { trace.forEach(([e]) => e.setAttribute('opacity', '0')); wakeAt(t - SU.B); }
  }
  function suRun(fn, T, from) {
    stop(); cur = null;
    if (suPlay) { clearTimeout(suPlay); cancelAnimationFrame(suPlay); }
    if (!$('ign').checked) { $('ign').checked = true; $('ign').dispatchEvent(new Event('input')); }
    if ($('gear').value === '') $('gear').value = 'N';
    const t0 = performance.now() - (from || 0) * 1000;
    const tick = (now) => { const t = (now - t0) / 1000; fn(Math.min(t, T)); if (t < T) suPlay = nextFrame(tick); else suPlay = null; };
    suPlay = nextFrame(tick);
  }
  const wake = (from) => suRun(wakeAt, SU.T, from), start = (from) => suRun(startAt, SU.B + SU.T, from);
  $('su').addEventListener('click', () => wake(0));
  $('st').addEventListener('click', () => start(0));
  // ignition off -> on plays the wake
  let ignWas = $('ign').checked;
  $('ign').addEventListener('change', () => { const on = $('ign').checked; if (on && !ignWas && !scripted) wake(0); ignWas = on; });
  // ?wake=1.2 or ?start=1.2 shows that moment; add &hold=2 to play for 2 s from there (screenshots)
  [['wake', wake, wakeAt], ['startup', wake, wakeAt], ['start', start, startAt], ['welcome', start, startAt]].forEach(([k, go, at]) => {
    if (!q.has(k)) return;
    $('gear').value = q.get('gear') || 'N';
    const t = +q.get(k), hold = +(q.get('hold') || 0);
    setTimeout(() => { if (hold) { go(t); setTimeout(() => { clearTimeout(suPlay); suPlay = null; }, hold * 1000); } else at(t); }, 0);   // after the page's first redraw
  });
