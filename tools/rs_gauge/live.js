// RS gauge live layers. CFG.pos has one row per 10 rpm: [barX, barY, barPhi, redX, redY, redPhi].
// A clip path's local +x side is "after" its edge.
// Skip DOM writes that would not change anything. The phone feeds the gauge ten times a second and
// most attributes (ignition look, red zone, digit colours, block visibility) stay the same between samples;
// an unchanged setAttribute still costs the browser style work. Applies to every script on the page.
(function () {
  const set = Element.prototype.setAttribute, rem = Element.prototype.removeAttribute;
  Element.prototype.setAttribute = function (n, v) { v = String(v); if (this.getAttribute(n) !== v) set.call(this, n, v); };
  Element.prototype.removeAttribute = function (n) { if (this.hasAttribute(n)) rem.call(this, n); };
})();
(function () {
  const $ = (id) => document.getElementById(id);
  const svg = document.querySelector('#g svg');
  const N = CFG.pos.length - 1;
  function pose(r) {
    const f = Math.max(0, Math.min(N, r * 100)), i = Math.min(N - 1, Math.floor(f)), t = f - i;
    const a = CFG.pos[i], b = CFG.pos[i + 1];
    return a.map((v, k) => v + (b[k] - v) * t);
  }
  const tf = (x, y, phi) => `translate(${x.toFixed(2)},${y.toFixed(2)}) rotate(${phi.toFixed(2)})`;
  const st = { rpm: 0.9, redline: 7.5, on: true, sweep: false, flashOn: false, armed: false };

  function setRedline(R) {
    const p = pose(R), t = tf(p[3], p[4], p[5]);
    $('zoneclip-path').setAttribute('transform', t);
    $('blade-rim-front').setAttribute('transform', t);
    for (let d = 1; d <= 8; d++) {
      const el = $('d' + d); if (!el) continue;
      if (st.on && R < d) el.setAttribute('stroke', CFG.red); else el.removeAttribute('stroke');
    }
  }
  function setLive(rpm, R) {
    const p = pose(rpm);
    $('rpmbar').setAttribute('visibility', st.on && rpm > 0.05 ? 'visible' : 'hidden');
    $('fbp').setAttribute('transform', tf(p[0], p[1], p[2]));
    // five fixed blocks, on/off; block i lights at R - CFG.blocks[i]
    let lit = 0;
    CFG.blocks.forEach((off, i) => { const on = st.on && rpm >= R - off; if (on) lit++; $('b' + i).setAttribute('visibility', on ? 'visible' : 'hidden'); });   // no tint copies on the bar
    const armed = lit === CFG.blocks.length;                      // all five lit: time to shift
    st.armed = armed;
    $('flash').setAttribute('visibility', armed && st.flashOn ? 'visible' : 'hidden');
  }
  function setIgnition(on) {
    $('outline').setAttribute('color', on ? CFG.ink.on : CFG.ink.off);
    svg.querySelectorAll('pattern#dots').forEach((p) => p.setAttribute('color', on ? CFG.ink.on : CFG.ink.off));
    $('redzone').setAttribute('visibility', on ? 'visible' : 'hidden');
    $('st-on').setAttribute('visibility', on ? 'visible' : 'hidden');   // READY / OFF are Barlow outlines
    $('st-off').setAttribute('visibility', on ? 'hidden' : 'visible');
  }
  function redlineNow() {
    const car = $('car').value;
    if (car === 'rs5') return 6.7;
    if (car === 'custom') return +$('rl').value / 1000;
    return +$('oil').value >= CFG.fa24.oilC ? CFG.fa24.warm : CFG.fa24.cold;   // FA24: never above 4000 on cold oil
  }
  function render() {
    st.on = $('ign').checked; st.redline = redlineNow(); st.rpm = +$('rpm').value / 1000;
    $('rpmo').textContent = $('rpm').value; $('oilo').textContent = $('oil').value; $('rlo').textContent = $('rl').value;
    setIgnition(st.on); setRedline(st.redline); setLive(st.rpm, st.redline);
  }
  ['rpm', 'oil', 'rl', 'car', 'ign'].forEach((id) => $(id).addEventListener('input', render));
  $('car').addEventListener('change', render); $('ign').addEventListener('change', render);
  // the flash clock only redraws while all five lights are lit (not 8 times a second always)
  setInterval(() => { st.flashOn = !st.flashOn; if (st.armed) setLive(st.rpm, st.redline); }, 500 / CFG.flashHz);
  let t0 = 0;
  function tick(ts) {
    if (!st.sweep) return;
    if (!t0) t0 = ts;
    const T = 4000, u = ((ts - t0) % T) / T, top = st.redline * 1000 + 250;
    const v = u < 0.7 ? 900 + (top - 900) * (u / 0.7) : top - (top - 900) * ((u - 0.7) / 0.3);
    $('rpm').value = Math.round(v); render(); requestAnimationFrame(tick);
  }
  $('sweep').addEventListener('click', () => { st.sweep = !st.sweep; $('sweep').textContent = st.sweep ? 'Stop' : 'Sweep'; t0 = 0; if (st.sweep) requestAnimationFrame(tick); });
  // ?rpm=5200&car=rs5&oil=60&rl=6700&ign=0&flash=1 presets the controls (for screenshots)
  const q = new URLSearchParams(location.search);
  ['rpm', 'oil', 'rl'].forEach((k) => { if (q.has(k)) $(k).value = q.get(k); });
  if (q.has('car')) $('car').value = q.get('car');
  if (q.has('ign')) $('ign').checked = q.get('ign') !== '0';
  if (q.has('flash')) st.flashOn = q.get('flash') === '1';
  render();
})();
