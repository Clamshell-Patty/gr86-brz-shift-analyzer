  // ---------------------------------------------------------------- phone tach
  // Served by the LILYGO display at /tach. The demo controls stay hidden and are driven from
  // /api/state (the display's own decoded values) ten times a second. Brand neutral: no names on screen.
  // Ignition = car data arriving (live, loss or stale), as on the LCD; off -> on plays the Wake.
  // Gear rules: N only below 1 km/h; blank while moving in neutral and while the
  // clutch is in. Missing speed hides the readout instead of showing 0.
  if (q.has('phone')) {
    document.body.classList.add('phone');
    $('rostyle').value = 'big'; $('mode').value = ''; $('car').value = 'fa24';
    let busy = false, failures = 0;
    const put = (id, v) => { const e = $(id); if (String(e.value) !== String(v)) { e.value = v; e.dispatchEvent(new Event('input')); } };
    const feed = async () => {
      if (busy || document.hidden) return;
      busy = true;
      try {
        // ?mock=<state JSON> replays one fixed reply (bench screenshots without the board)
        const r = q.has('mock') ? { json: async () => JSON.parse(q.get('mock')) } : await fetch('/api/state', { cache: 'no-store' });
        const s = await r.json(), t = s.telemetry || {};
        failures = 0;
        const on = s.link === 'live' || s.link === 'loss' || s.link === 'stale';
        if ($('ign').checked !== on) { $('ign').checked = on; $('ign').dispatchEvent(new Event('input')); $('ign').dispatchEvent(new Event('change')); }
        // oil and rpm are written quietly and the gauge redraws once per sample, not once per changed field
        let redraw = false;
        const quiet = (id, v) => { const e = $(id); if (String(e.value) !== String(v)) { e.value = v; redraw = true; } };
        quiet('oil', t.oilC == null ? 20 : Math.round(t.oilC));   // the sliders' own steps, so an unchanged value never redraws
        if (!suActive) {
          const kmh = t.speedKmh, clutch = t.clutch === true;
          let gear = t.gear == null ? '' : String(t.gear);
          if (gear === 'N' && kmh != null && kmh >= 1) gear = '';
          if (clutch) gear = '';
          $('clutch').checked = clutch;
          $('ro').checked = !on || kmh != null;
          scripted = true;
          quiet('rpm', t.rpm == null ? 0 : Math.round(t.rpm / 10) * 10);
          put('spd', kmh == null ? 0 : Math.round(kmh));
          $('gear').value = gear;
          scripted = false;
          ro();
        }
        if (redraw) $('rpm').dispatchEvent(new Event('input'));
      } catch (_) {
        if (++failures === 20) { $('ign').checked = false; $('ign').dispatchEvent(new Event('input')); $('ign').dispatchEvent(new Event('change')); }
      }
      busy = false;
    };
    setInterval(feed, 100);
    start(0);   // the Welcome on opening the page
    // draw the Welcome's first frame (black) now, then show the gauge, so it never flashes at full size
    startAt(0); document.body.classList.remove('boot');
  }
