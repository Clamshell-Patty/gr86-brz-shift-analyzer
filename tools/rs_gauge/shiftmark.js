// Shift marks add-on (not an RS feature). Its own layer, switched on/off.
//  - clutch pressed: a line is recorded across the rpm bar at that rpm, parallel to the bar edge.
//  - rpm below the mark (upshift drop): the bar between rpm and the mark shows white at half opacity.
//  - rpm above the mark (downshift blip): the mark turns black on the white bar (a white copy under the
//    bar and a black copy on top, clipped to the filled bar).
//  - clutch released: mark and ghost fade away.
//  - gear lines at each gear's rpm for the current speed: the next downshift gear always, faint; with the
//    clutch in, every other gear with its number. Downshift colour: white, yellow above 4000, red above 6500.
//    Upshift gears blue.
window.SM = (function () {
  const $ = (id) => document.getElementById(id);
  const N = CFG.pos.length - 1;
  const C = CFG_SM;
  function pose(r) {
    const f = Math.max(0, Math.min(N, r * 100)), i = Math.min(N - 1, Math.floor(f)), t = f - i;
    const a = CFG.pos[i], b = CFG.pos[i + 1];
    return a.slice(0, 3).map((v, k) => v + (b[k] - v) * t);
  }
  const tf = (p) => `translate(${p[0].toFixed(2)},${p[1].toFixed(2)}) rotate(${p[2].toFixed(2)})`;
  const vis = (id, on) => $(id).setAttribute('visibility', on ? 'visible' : 'hidden');
  const st = { mark: null, clutch: false, relT: null, from: 0, last: null, raf: 0 };
  const target = (kmh, g) => kmh * C.rpmPerKmh[g] / 1000;
  function downCol(r) { return r > C.redAt ? C.red : r > C.yellowAt ? C.yellow : C.white; }
  // s: {on, rpm (x1000), clutch (bool), kmh, gear ('1'..'6', 'N', 'R', 'P', '' while shifting), now (ms, optional)}
  // With `now` the caller owns the clock (scripted timeline: scrub and pause freeze the fade); without it, wall time.
  function update(s) {
    st.last = s;
    const own = s.now === undefined, now = own ? performance.now() : s.now;
    if (s.clutch && !st.clutch) { st.mark = s.rpm; st.relT = null; st.from = +s.gear || st.from; }   // record
    if (!s.clutch && st.clutch) st.relT = now;                                                         // start fade
    if (!s.clutch && +s.gear) st.from = +s.gear;
    st.clutch = s.clutch;
    let a = 1;
    if (st.relT !== null) { a = 1 - (now - st.relT) / C.fadeMs; if (a <= 0) { st.mark = null; st.relT = null; a = 0; } }
    const show = s.on && st.mark !== null;
    if (show) {
      const p = tf(pose(st.mark));
      ['sm-mark-w', 'sm-mark-b'].forEach((id) => { $(id).setAttribute('transform', p); $(id).setAttribute('opacity', a); });
      $('ghostp').setAttribute('transform', p); $('sm-ghost').setAttribute('opacity', a);
    }
    ['sm-mark-w', 'sm-mark-b'].forEach((id) => vis(id, show));
    vis('sm-ghost', show && s.rpm < st.mark);
    // gear lines
    const g0 = s.clutch ? st.from : (+s.gear || 0);
    for (let g = 1; g <= 6; g++) {
      const r = target(s.kmh, g);
      const inRange = s.on && g0 && s.kmh >= C.minKmh && g !== g0 && r > 0.3 && r < 8.0;
      const on = inRange && (s.clutch || g === g0 - 1);
      const col = g < g0 ? downCol(r) : C.up;
      const op = s.clutch ? C.clutchOp : C.nextOp;
      const L = $('sm-gl' + g), T = $('sm-gn' + g);
      vis('sm-gl' + g, on); vis('sm-gn' + g, on && s.clutch);
      if (!on) continue;
      const p = pose(r);
      L.setAttribute('transform', tf(p)); L.setAttribute('fill', col); L.setAttribute('fill-opacity', op);
      // number beside the line, upright, in the middle of the channel on the high-rpm side
      const ph = p[2] * Math.PI / 180, [lx, ly] = C.labelAt;
      const x = p[0] + lx * Math.cos(ph) - ly * Math.sin(ph), y = p[1] + lx * Math.sin(ph) + ly * Math.cos(ph);
      T.setAttribute('transform', `translate(${(x).toFixed(2)},${(y - C.labelWH[1] / 2).toFixed(2)})`);
      T.setAttribute('stroke', col); T.setAttribute('stroke-opacity', op);
    }
    if (own && st.relT !== null && !st.raf) st.raf = setTimeout(() => { st.raf = 0; update(st.last); }, 16);
  }
  function reset() { st.mark = null; st.clutch = false; st.relT = null; st.from = 0; if (st.raf) { clearTimeout(st.raf); st.raf = 0; } }
  return { update, target, reset };
})();
