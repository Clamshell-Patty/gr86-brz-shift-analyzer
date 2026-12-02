// Readout add-on (speed, gear, drive mode). Separate from the tach: RO.update({...}) redraws it and
// RO.show(false) hides the whole group. CFG_RO comes from readout.py: per style, glyph tables for the
// stroked speed/gear glyphs, the "km/h" outline and one red outline per drive mode.
window.RO = (function () {
  const $ = (id) => document.getElementById(id);
  const NS = 'http://www.w3.org/2000/svg';
  function run(g, text, role, colors) {
    while (g.firstChild) g.removeChild(g.firstChild);
    g.setAttribute('stroke-width', role.s);
    const ws = [...text].map((c) => role.glyphs[c].w);
    let x = CFG_RO.cx - (ws.reduce((a, b) => a + b, 0) + role.gap * (ws.length - 1)) / 2;
    if (ws.length === 1) x += role.glyphs[text].ox || 0;   // a lone glyph is centred by its ink (the "1")
    [...text].forEach((c, i) => {
      const p = document.createElementNS(NS, 'path');
      p.setAttribute('d', role.glyphs[c].d);
      if (colors && colors[c]) p.setAttribute('stroke', colors[c]);
      p.setAttribute('transform', `translate(${x.toFixed(2)},${role.top})`);
      g.appendChild(p); x += ws[i] + role.gap;
    });
  }
  function show(on) { $('readout').setAttribute('visibility', on ? 'visible' : 'hidden'); }
  // s: {style: 'audi'|'big', speed (km/h), gear ('P','R','N','1'..'6'), mode ('' or 'MANUAL'/'TRACK'), ign}
  function update(s) {
    const S = CFG_RO.styles[s.style];
    $('readout').setAttribute('color', s.ign ? CFG_RO.ink.on : CFG_RO.ink.off);
    // big style: P N R and the bare number, no D/M letter
    const gear = s.style === 'big' && /^[DM]\d$/.test(s.gear) ? s.gear.slice(1) : s.gear;
    run($('ro-gear'), gear, S.gear, CFG_RO.gearColors[s.style]);   // big style: orange R
    run($('ro-speed'), String(Math.max(0, Math.min(999, Math.round(s.speed)))), S.speed);
    $('ro-kmh').setAttribute('d', S.kmh);
    $('ro-mode').setAttribute('d', s.mode ? S.modes[s.mode] : '');
    $('ro-mode').setAttribute('fill', CFG_RO.modeColors[s.mode] || 'currentColor');   // MANUAL white, TRACK red
    // ignition off (the ignition-off photo): only the gear stays, in the off ink
    const v = s.ign ? 'visible' : 'hidden';
    ['ro-speed', 'ro-kmh', 'ro-div', 'ro-mode'].forEach((id) => $(id).setAttribute('visibility', v));
  }
  return { update, show };
})();
