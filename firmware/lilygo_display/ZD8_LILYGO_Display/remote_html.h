#pragma once
static const char kRemoteHtml[] = R"ZD8HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="color-scheme" content="dark">
<meta name="theme-color" content="#000000">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="ZD8 Remote">
<meta name="format-detection" content="telephone=no,address=no,email=no">
<meta name="referrer" content="no-referrer">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; connect-src 'self'; frame-src 'self'; font-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<title>ZD8 Display Remote</title>
<!--
  Same-origin API used by this page (no credentials, no external resources):
    GET  /api/state    -> {page, brightness, source, link, telemetry}
    POST /api/control  -> same reply; body "page=<slug>" or "brightness=<1..16>",
                          header X-ZD8-Remote: 1
  telemetry = {rpm, speedKmh, gear, throttlePct, brakeKpa, clutch, oilC, coolantC, fuelLitres?}
    numbers: finite number or null; gear: string or null; clutch: boolean or null.
    fuelLitres is optional: an estimate in litres, 0..50, or null. Omitted, out of
    range or mistyped shows "--".
    The board enforces freshness. The page never turns null into 0, and blanks
    every value if no valid reply has arrived for TELEM_HOLD_MS or the phone
    loses its connection to the display.
    GET  /api/readings -> the /api/state fields plus
                          frames: [[id, flags, dlc, sourceAgeMs, "HEX"], ...]
                          (flags bit0 extended, bit1 RTR; RTR has no data),
                          omitted frame arrivals, and wheels: null or four km/h estimates.
    GET  /api/game     -> the /api/state fields plus game: the display's Alcy1 scorer
                          state (view, session, last eight results, the result on
                          screen with its age in ms). The Alcy1 tab draws it with the
                          renderer copied from tools/alcy1-shift-game.html.
  /can-replay.js supplies CanReplay.fields/groups: the signal catalog and decoders.
  /barlow-600.ttf and /barlow-700.ttf: Barlow (SIL OFL 1.1) for the Alcy1 canvas only.
-->
<style>
@font-face{font-family:"Barlow";font-weight:600;font-display:swap;src:url(/barlow-600.ttf) format("truetype")}
@font-face{font-family:"Barlow";font-weight:700;font-display:swap;src:url(/barlow-700.ttf) format("truetype")}
:root{
  --bg:#000;--ink:#fff;--dim:#8B8F96;--line:#26282B;--edge:#2A2E2C;--panel:#0B0F0D;
  --yel:#FFD500;--grn:#3DDC84;--red:#C8323C;--ice:#7FD4FF;--faint:#5A5D62;--press:#161B18;
  --sans:-apple-system,BlinkMacSystemFont,"SF Pro Text","Helvetica Neue",system-ui,sans-serif;
  --mono:ui-monospace,"SF Mono",SFMono-Regular,Menlo,Consolas,monospace;
  --num:"DIN Alternate","DIN Condensed","SF Pro Display",-apple-system,BlinkMacSystemFont,"Helvetica Neue",system-ui,sans-serif;
  --cond:"Avenir Next Condensed","Arial Narrow","Roboto Condensed",-apple-system,system-ui,sans-serif;
  --hatch:repeating-linear-gradient(-45deg,#0B0F0D 0 6px,#171C19 6px 8px);
}
*{box-sizing:border-box;margin:0;padding:0}
[hidden]{display:none!important}
html{background:var(--bg);color-scheme:dark;-webkit-text-size-adjust:100%;text-size-adjust:100%}
body{
  min-height:100vh;min-height:100dvh;background:var(--bg);color:var(--ink);
  font:16px/1.35 var(--sans);-webkit-font-smoothing:antialiased;overscroll-behavior-y:none;
}
.app{
  display:flex;flex-direction:column;gap:12px;width:100%;max-width:1200px;margin:0 auto;
  min-height:100vh;min-height:100dvh;
  padding:calc(env(safe-area-inset-top) + 10px) max(14px,env(safe-area-inset-right))
          calc(env(safe-area-inset-bottom) + 14px) max(14px,env(safe-area-inset-left));
}
.app[data-tab="dash"]{height:100vh;height:100dvh;min-height:280px}
button{
  font:inherit;color:inherit;background:none;border:0;border-radius:0;cursor:pointer;
  -webkit-tap-highlight-color:transparent;-webkit-touch-callout:none;touch-action:manipulation;
  -webkit-user-select:none;user-select:none;
}
button:disabled{cursor:default}
:focus-visible{outline:2px solid var(--yel);outline-offset:3px}
.sr{position:absolute!important;width:1px;height:1px;overflow:hidden;clip:rect(0 0 0 0);clip-path:inset(50%);white-space:nowrap}
.label{font-size:12px;font-weight:600;letter-spacing:.14em;text-transform:uppercase;color:var(--dim)}

/* ---------- Header: one compact strip on both tabs.
   View tabs at the left edge, phone and car-data status at the right edge. ---------- */
.top{flex:none;display:flex;align-items:center;gap:4px;height:40px;min-width:0}
.brand{display:none}
.mark{flex:none;width:28px;height:18px;color:var(--yel)}
h1{font-size:19px;font-weight:700;letter-spacing:.06em;text-transform:uppercase;white-space:nowrap}
.sub{font-size:13px;color:var(--dim)}
.connbox{margin-left:auto;flex:0 1 auto;min-width:0;display:flex;align-items:center;gap:4px}
.ck{display:inline-flex;align-items:center;gap:0;font:600 11px/1 var(--cond);letter-spacing:.14em;text-transform:uppercase;color:var(--dim);white-space:nowrap}
.ic{flex:none;width:14px;height:14px}
.tabs{flex:none;display:flex;gap:2px}
.tab{
  position:relative;height:40px;width:44px;padding:0;background:var(--panel);border:1px solid var(--edge);
  color:var(--dim);font:600 13px/1 var(--cond);letter-spacing:.14em;text-transform:uppercase;
  display:flex;align-items:center;justify-content:center;gap:6px;
}
/* Names stay available to assistive tech; portrait shows icons, landscape shows names. */
.lt{position:absolute;width:1px;height:1px;overflow:hidden;clip:rect(0 0 0 0);clip-path:inset(50%);white-space:nowrap}
.tab svg{flex:none;width:18px;height:18px}
/* HUD: mirror the dashboard left-to-right so its windshield reflection reads normally.
   Only the Overview tiles and the Alcy1 screen flip; the header and the other tabs stay readable. */
.hud{display:none}
.app[data-tab="dash"] .hud,.app[data-tab="game"] .hud{display:flex}
.hud[aria-pressed="true"]{color:var(--ink);border-color:#3A3F3C}
.hud[aria-pressed="true"]::before{border-color:var(--yel)}
.hud[aria-pressed="true"]::after{content:"";position:absolute;left:-1px;right:-1px;bottom:-1px;height:3px;background:var(--yel)}
.app.mirror .dash{transform:scaleX(-1)}
.app.mirror .game canvas{transform:scaleX(-1)}
.top .chip{flex:0 1 auto;min-width:0;overflow:hidden;text-overflow:ellipsis;padding:5px 6px;font-size:10px;letter-spacing:.1em}
.dstat{display:none;align-items:center;gap:4px;min-width:0;flex:0 1 auto}
.dage{flex:0 1 auto;min-width:0;overflow:hidden;text-overflow:ellipsis;font:500 11px/1.2 var(--mono);color:var(--dim);white-space:nowrap}
.dage.warn{color:var(--yel)}
.dage:empty{display:none}

/* Overview, Alcy1 and Readings: the strip also carries car-data status. */
.app[data-tab="dash"],.app[data-tab="game"],.app[data-tab="readings"]{gap:6px;padding-top:calc(env(safe-area-inset-top) + 4px)}
.app[data-tab="dash"] .dstat,.app[data-tab="game"] .dstat,.app[data-tab="readings"] .dstat{display:flex}

/* ---------- Alcy1: the display's game screen at 320:170, as large as fits. ---------- */
.app[data-tab="game"]{height:100vh;height:100dvh;min-height:240px}
.game{flex:1 1 auto;min-height:0;display:flex;flex-direction:column;gap:6px}
/* v0.5.0 Tach: the gauge page served at /tach, framed; loaded only while this tab is open */
.app[data-tab="tach"]{height:100vh;height:100dvh;min-height:240px}
.tachp{flex:1 1 auto;min-height:0;display:flex;background:#000}
.tachp iframe{flex:1 1 auto;width:100%;min-height:0;border:0;background:#000}
.gbox{flex:1 1 auto;min-height:0;display:flex;align-items:center;justify-content:center;transition:opacity .2s}
.gbox.stale{opacity:.3}
.gbox canvas{display:block;background:#000;outline:1px solid var(--edge)}
.gnote{flex:none;min-height:18px;font-size:13px;line-height:18px;color:var(--dim);text-align:center}
.gnote.bad{color:var(--red)}
.tab::before{content:"";position:absolute;left:-1px;top:-1px;width:8px;height:8px;
  border-left:2px solid var(--faint);border-top:2px solid var(--faint)}
.tab:active{background:var(--press)}
.tab[aria-selected="true"]{color:var(--ink);border-color:#3A3F3C}
.tab[aria-selected="true"]::before{border-color:var(--yel)}
.tab[aria-selected="true"]::after{content:"";position:absolute;left:-1px;right:-1px;bottom:-1px;height:3px;background:var(--yel)}

.chip{
  flex:none;display:inline-block;font-size:11px;font-weight:700;letter-spacing:.14em;text-transform:uppercase;
  line-height:1;padding:8px 10px;border:1px solid var(--edge);color:var(--dim);white-space:nowrap;
}
.chip.ok{background:var(--grn);border-color:var(--grn);color:#000}
.chip.warn{background:var(--yel);border-color:var(--yel);color:#000}
.chip.bad{background:var(--red);border-color:var(--red);color:#fff}
.chip.note{border-color:var(--yel);color:var(--yel)}

/* ---------- Dashboard ---------- */
.dash{
  position:relative;flex:1 1 auto;min-height:0;display:grid;gap:6px;
  grid-template-columns:repeat(3,minmax(0,1fr));
  grid-template-rows:minmax(0,.7fr) minmax(0,1.3fr) minmax(0,.9fr) minmax(0,.85fr) minmax(0,.85fr);
  grid-template-areas:"tach tach tach" "rpm rpm gear" "spd spd spd" "fuel oil cool" "ped ped ped";
}
.dash:focus{outline:none}
.dash:focus-visible{outline:2px solid var(--yel);outline-offset:2px}

.tile{
  --ch:14px;--hdr:20px;--k:1.15;--w:.5;
  position:relative;min-width:0;min-height:0;container-type:size;
  display:flex;flex-direction:column;gap:2px;padding:8px 10px 8px 12px;background:var(--edge);
  clip-path:polygon(0 0,calc(100% - var(--ch)) 0,100% var(--ch),100% 100%,0 100%);
}
.tile::before{content:"";position:absolute;inset:1px;background:var(--panel);
  clip-path:polygon(0 0,calc(100% - var(--ch) + .6px) 0,100% calc(var(--ch) - .6px),100% 100%,0 100%)}
.tile>*{position:relative}
.tile.nd::before{background:var(--hatch)}
.th{flex:none;display:flex;align-items:baseline;justify-content:space-between;gap:8px;height:18px;min-width:0}
.tl{font:600 13px/18px var(--cond);letter-spacing:.12em;text-transform:uppercase;color:var(--dim);white-space:nowrap}
.tu{font:500 12px/18px var(--mono);color:var(--dim);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.tv{flex:1 1 0;min-height:0;min-width:0;display:flex;align-items:center;justify-content:flex-end;overflow:hidden}
.big{
  display:block;font-family:var(--num);font-weight:700;line-height:.8;letter-spacing:-.02em;
  font-variant-numeric:tabular-nums lining-nums;white-space:nowrap;color:var(--ink);
  transform:skewX(-7deg);padding:0 .05em;
  font-size:clamp(28px,10vmin,120px);
  font-size:min(calc((100cqh - var(--hdr)) * var(--k)),calc(100cqw * var(--w)));
}
.tile.nd .big{color:var(--dim)}
.un{flex:none;align-self:flex-end;margin:0 0 4px 6px;font:600 14px/1 var(--mono);color:var(--dim)}

.spd{grid-area:spd;--w:.46}
.fuel{grid-area:fuel;--w:.44}
.rpm{grid-area:rpm;--w:.36}
/* Gear: the numeral is centred in the whole tile, not in the area under the caption.
   Sized so its cap height clears the caption band at top and bottom. */
.gear{grid-area:gear;--k:1.3;--w:1.3}
.gear .tv{position:absolute;inset:0;justify-content:center;align-items:center}
.gear .big{font-size:min(calc((100cqh - 2 * var(--hdr)) * var(--k)),calc(100cqw * var(--w)))}
.gear.rev .big{color:var(--ice)}
.gx{font:700 10px/18px var(--mono);letter-spacing:.12em;text-transform:uppercase;color:var(--dim)}

/* Tach graph: one continuous fill, full width, no numeral (the RPM tile has it).
   Layers, bottom to top: static zone band (track background), #rpmFill, gray ticks. */
.tach{grid-area:tach;--yel-at:75%;--red-at:90.625%}
.rtrack{
  flex:1 1 0;min-height:0;position:relative;overflow:hidden;container-type:size;
  background:linear-gradient(90deg,#141917 0 var(--yel-at),#3A3310 var(--yel-at) var(--red-at),#3D1518 var(--red-at) 100%);
}
.tach.nd .rtrack::before{content:"";position:absolute;inset:0;
  background:repeating-linear-gradient(-45deg,transparent 0 6px,rgba(255,255,255,.05) 6px 8px)}
.rfill{
  position:absolute;left:0;top:0;bottom:0;width:0;
  background:linear-gradient(90deg,var(--ink) 0 var(--yel-at),var(--yel) var(--yel-at) var(--red-at),var(--red) var(--red-at) 100%);
  background-repeat:no-repeat;background-size:100cqw 100%;
}
.rticks{position:absolute;inset:0}
.rticks i{position:absolute;bottom:0;width:1px;height:16%;margin-left:-.5px;background:var(--faint)}
.rticks i.mj{height:30%}
.rticks i:first-child{margin-left:0}
.rticks i:last-child{margin-left:-1px}
@supports (text-box:trim-both cap alphabetic){
  .gear .big{line-height:1;text-box:trim-both cap alphabetic}
}
.tticks{flex:none;position:relative;height:14px;font:600 11px/14px var(--mono);color:var(--dim)}
.tticks span{position:absolute;top:0;transform:translateX(-50%)}
.tticks span:first-child{transform:none}
.tticks span:last-child{transform:translateX(-100%)}

.temp{--w:.4}
.temp .tl{letter-spacing:.06em;overflow:hidden;text-overflow:ellipsis;min-width:0}
#oilT{grid-area:oil}
#coolT{grid-area:cool}
.tile>.stripe{position:absolute;left:1px;top:1px;bottom:1px;width:4px;background:var(--line)}
.temp[data-band="cold"] .stripe{background:var(--ice)}
.temp[data-band="ok"] .stripe{background:var(--grn)}
.temp[data-band="warm"] .stripe{background:var(--yel)}
.temp[data-band="hot"] .stripe{background:var(--red)}
.bw{font:700 10px/1 var(--mono);letter-spacing:.1em;text-transform:uppercase;padding:3px 5px;flex:none;
  border:1px solid var(--edge);color:var(--dim);align-self:center;white-space:nowrap}
.bw.cold{background:var(--ice);border-color:var(--ice);color:#000}
.bw.ok{background:var(--grn);border-color:var(--grn);color:#000}
.bw.warm{background:var(--yel);border-color:var(--yel);color:#000}
.bw.hot{background:var(--red);border-color:var(--red);color:#fff}

.peds{grid-area:ped;display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:6px;min-height:0;min-width:0}
.ped{--ch:10px;--hdr:32px;--w:.36}
.pbar{flex:none;height:8px;margin-top:2px;background:var(--line);overflow:hidden}
.pbar>i{display:block;height:100%;width:0}
#thrF{background:var(--grn)}
#brkF{background:var(--red)}
.tile.nd .pbar{background:transparent;box-shadow:inset 0 0 0 1px var(--line)}
.pbar.ghost{visibility:hidden}
.clu .tv{justify-content:flex-end}
.word{display:block;font-family:var(--cond);font-weight:700;line-height:1;letter-spacing:.08em;text-transform:uppercase;white-space:nowrap;
  font-size:22px;font-size:min(calc((100cqh - var(--hdr)) * .62),calc(100cqw * .22))}
.clu.nd .word{color:var(--dim)}
.clu.down::before{background:var(--ink)}
.clu.down .tl,.clu.down .tu,.clu.down .word{color:#000}

.banner{
  position:absolute;inset:0;z-index:2;display:flex;flex-direction:column;align-items:center;justify-content:center;
  gap:12px;padding:16px;text-align:center;background:rgba(0,0,0,.8);
}
.bt{font:700 18px/1.2 var(--cond);letter-spacing:.12em;text-transform:uppercase}
.banner.bad .bt{color:#FF6B73}
.bh{font-size:14px;color:var(--dim);max-width:34em}
.banner .retry{justify-self:auto}

/* ---------- Settings (original remote controls) ---------- */
.settings{width:100%;max-width:540px;margin:0 auto;display:grid;gap:22px}
.col{display:grid;gap:22px;align-content:start}

.sec{display:grid;gap:12px}
.sechead{display:flex;justify-content:space-between;align-items:baseline;gap:12px}

.card{--ch:16px;position:relative;padding:16px;background:var(--edge);
  clip-path:polygon(0 0,calc(100% - var(--ch)) 0,100% var(--ch),100% 100%,0 100%)}
.card::before{content:"";position:absolute;inset:1px;background:var(--panel);
  clip-path:polygon(0 0,calc(100% - var(--ch) + .6px) 0,100% calc(var(--ch) - .6px),100% 100%,0 100%)}
.card>*{position:relative}

.pages{display:grid;gap:10px}
.page{
  position:relative;display:grid;grid-template-columns:76px 1fr auto;align-items:center;gap:14px;
  width:100%;min-height:78px;padding:12px 14px 12px 18px;text-align:left;
  background:var(--panel);border:1px solid var(--edge);transition:background-color .12s;
}
.page::before{content:"";position:absolute;left:-1px;top:-1px;width:10px;height:10px;
  border-left:2px solid var(--faint);border-top:2px solid var(--faint)}
.page:active:not(:disabled){background:var(--press)}
.page:disabled{opacity:.45}
.page.on{border-color:#3A3F3C}
.page.on::before{border-color:var(--yel)}
.page.on::after{content:"";position:absolute;left:-1px;top:-1px;bottom:-1px;width:4px;background:var(--yel)}
.page.pend{border-style:dashed;border-color:var(--yel)}
.app.stale .page.on::before{border-color:var(--faint)}
.app.stale .page.on::after{background:var(--faint)}
.thumb{display:block;width:76px;height:40px;color:var(--faint)}
.page.on .thumb{color:var(--ink)}
.page.pend .thumb{color:var(--yel)}
.pn{display:block;font-size:17px;font-weight:650}
.pd{display:block;margin-top:2px;font-size:13px;color:var(--dim)}
.ps{font-size:11px;font-weight:700;letter-spacing:.12em;text-transform:uppercase;color:var(--dim);white-space:nowrap}
.page.on .ps{color:var(--ink)}
.page.pend .ps{color:var(--yel)}
.app.stale .page.on .ps{color:var(--dim)}

.bstate{font-size:13px;color:var(--dim);text-align:right}
.bstate.pend{color:var(--yel)}
.bval{display:flex;align-items:baseline;gap:8px;min-height:58px}
.num{font:600 56px/1 var(--mono);font-variant-numeric:tabular-nums;letter-spacing:-.02em}
.app.stale .num{color:var(--dim)}
.of{font:500 17px var(--mono);color:var(--dim)}
.to{margin-left:auto;font:600 22px var(--mono);color:var(--yel);font-variant-numeric:tabular-nums}
.bctl{display:grid;grid-template-columns:56px 1fr 56px;gap:12px;align-items:center}
.step{position:relative;height:56px;display:grid;place-items:center;background:#000;border:1px solid var(--edge)}
.step::before{content:"";position:absolute;left:-1px;top:-1px;width:8px;height:8px;
  border-left:2px solid var(--faint);border-top:2px solid var(--faint)}
.step svg{width:20px;height:20px}
.step:active:not(:disabled){background:var(--press)}
.step:disabled{opacity:.35}
.slider{position:relative;height:64px;touch-action:pan-y;cursor:pointer;-webkit-user-select:none;user-select:none}
.slider.off{opacity:.45;cursor:default}
.slider input{position:absolute;inset:0;width:100%;height:100%;margin:0;opacity:0;pointer-events:none;
  -webkit-appearance:none;appearance:none}
.segs{position:absolute;left:0;right:0;top:4px;bottom:18px;display:grid;grid-template-columns:repeat(16,1fr);gap:3px;align-items:end}
.seg{height:var(--h);background:var(--line)}
.seg.on{background:var(--ink)}
.app.stale .seg.on{background:var(--dim)}
.seg.pend{background:transparent;box-shadow:inset 0 0 0 2px var(--yel)}
.knob{position:absolute;bottom:2px;left:0;width:20px;height:11px;margin-left:-10px;background:var(--yel);
  clip-path:polygon(50% 0,100% 55%,100% 100%,0 100%,0 55%);display:none}
.slider input:focus-visible~.segs{outline:2px solid var(--yel);outline-offset:6px}

.rows{display:grid}
.row{display:flex;justify-content:space-between;align-items:center;gap:12px;min-height:46px}
.row+.row{border-top:1px solid var(--line)}
.k{font-size:15px;color:var(--dim)}

.foot{display:grid;gap:12px;padding-top:14px;border-top:1px dashed var(--line);font-size:13px;color:var(--dim)}
.msg{color:var(--ink);font-size:14px;padding-left:10px;border-left:3px solid var(--edge)}
.msg.bad{border-color:var(--red)}
.msg.ok{border-color:var(--grn)}
.msg:empty{display:none}
.retry{justify-self:start;min-height:50px;padding:0 22px;border:1px solid var(--yel);color:var(--yel);
  font-size:14px;font-weight:650;letter-spacing:.1em;text-transform:uppercase}
.retry:active{background:var(--press)}
.legend{display:flex;flex-wrap:wrap;align-items:center;gap:6px 0}
.sw{display:inline-block;width:12px;height:12px;margin-right:6px}
.sw.c{background:var(--ink)}
.sw.p{box-shadow:inset 0 0 0 2px var(--yel);margin-left:16px}

/* ---------- Readings (catalog signals and raw frames) ---------- */
.readings{width:100%;max-width:1000px;margin:0 auto;display:grid;gap:12px;align-content:start}
.rhead{display:flex;flex-wrap:wrap;align-items:center;gap:6px 12px;min-height:28px}
.rage{font:500 13px/1.3 var(--mono);color:var(--dim);font-variant-numeric:tabular-nums}
.romit{font:700 11px/1 var(--mono);letter-spacing:.08em;text-transform:uppercase;color:var(--yel);border:1px solid var(--yel);padding:5px 7px}
.rgroups{display:grid;gap:12px;grid-template-columns:repeat(auto-fill,minmax(min(100%,320px),1fr));align-items:start}
.rlist{display:grid}
.rrow{display:grid;grid-template-columns:minmax(0,1fr) auto;column-gap:12px;align-items:center;padding:8px 0}
.rrow+.rrow{border-top:1px solid var(--line)}
.rl{grid-column:1;grid-row:1;font-size:15px;line-height:1.25}
.rm{grid-column:1;grid-row:2;margin-top:2px;font:500 11px/1.3 var(--mono);color:var(--dim);font-variant-numeric:tabular-nums}
.rv{grid-column:2;grid-row:1/span 2;display:flex;align-items:baseline;justify-content:flex-end;gap:4px;white-space:nowrap}
.rx{font:700 26px/1 var(--num);font-variant-numeric:tabular-nums lining-nums;color:var(--ink)}
.ru{font:500 12px/1 var(--mono);color:var(--dim)}
.rrow:not([data-st="fresh"]) .rx{color:var(--faint)}
.rrow[data-st="stale"] .rm,.rrow[data-st="nodecode"] .rm{color:var(--yel)}
.rrow[data-st="fresh"] .rx.b1{font:700 13px/1 var(--mono);letter-spacing:.1em;text-transform:uppercase;padding:5px 8px;background:var(--ink);color:#000}
.rrow[data-st="fresh"] .rx.b0{font:700 13px/1 var(--mono);letter-spacing:.1em;text-transform:uppercase;padding:4px 7px;border:1px solid var(--faint);color:var(--dim)}
.rawbox summary{display:flex;align-items:center;gap:10px;min-height:44px;cursor:pointer;list-style:none}
.rawbox summary::-webkit-details-marker{display:none}
.rawbox summary::before{content:"";flex:none;border-left:7px solid var(--yel);border-top:5px solid transparent;border-bottom:5px solid transparent;transition:transform .12s}
.rawbox[open] summary::before{transform:rotate(90deg)}
.rawwrap{overflow-x:auto;-webkit-overflow-scrolling:touch;margin-top:8px}
.raw{border-collapse:collapse;width:100%;font:500 13px/1.3 var(--mono);font-variant-numeric:tabular-nums}
.raw th{font:600 11px/1.2 var(--cond);letter-spacing:.12em;text-transform:uppercase;color:var(--dim);text-align:left;padding:6px 8px;border-bottom:1px solid var(--edge);white-space:nowrap}
.raw td{padding:6px 8px;border-top:1px solid var(--line);white-space:nowrap}
.raw tr.unk td:first-child{color:var(--yel)}
.rempty{font-size:14px;color:var(--dim);padding:8px 0}
.rempty:empty{display:none}

/* Narrow portrait: five header buttons. Slimmer buttons and no status icons keep the chips whole. */
@media (max-width:440px){
  .top{gap:3px}
  .tabs{gap:1px}
  .tab{width:34px}
  .ck .ic{display:none}
  .top .chip{padding:5px 4px;letter-spacing:.04em}
}
@media (min-width:700px){
  .settings{max-width:1000px;grid-template-columns:minmax(0,1.15fr) minmax(0,1fr);column-gap:28px;align-items:start}
  .settings .foot{grid-column:1/-1}
}

/* ---------- Landscape: tab names visible. Below the graph: left RPM over pedals,
   middle gear, right a 2x2 of speed/fuel over oil/coolant. ---------- */
@media (orientation:landscape) and (min-width:560px){
  .tab{width:auto;padding:0 12px}
  .tab .lt{position:static;width:auto;height:auto;overflow:visible;clip:auto;clip-path:none}
  .dash{
    grid-template-columns:repeat(2,minmax(0,.65fr)) minmax(0,.8fr) repeat(2,minmax(0,.65fr));
    grid-template-rows:minmax(0,.8fr) minmax(0,1.1fr) minmax(0,1.1fr);
    grid-template-areas:"tach tach tach tach tach" "rpm rpm gear spd fuel" "ped ped gear oil cool";
  }
}
/* Phone landscape with Safari chrome: about 330 CSS px of height. */
@media (orientation:landscape) and (max-height:520px){
  .app{
    gap:6px;
    padding:max(6px,env(safe-area-inset-top)) max(12px,env(safe-area-inset-right))
            max(6px,calc(env(safe-area-inset-bottom) - 10px)) max(12px,env(safe-area-inset-left));
  }
  .sub{display:none}
  h1{font-size:15px}
  .brand{gap:8px}
  .dash{gap:5px}
  .peds{gap:5px}
  /* Compact strip: 3 px + 32 px + 4 px gap = tach top 39 px below the safe area. */
  .app[data-tab="dash"]{gap:4px;padding-top:calc(env(safe-area-inset-top) + 3px)}
  .top{height:32px}
  .tab{height:32px}
  .top .chip{padding:4px 6px}
  .tile{--ch:10px;--hdr:17px;padding:5px 8px 6px 10px}
  .ped{--hdr:28px}
  .th{height:16px}
  .tl,.tu,.gx{line-height:16px}
  .tl{font-size:12px}
  .tticks{height:12px;line-height:12px;font-size:10px}
  .pbar{height:6px}
}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
</head>
<body>
<main id="app" class="app" aria-busy="true" data-tab="dash">
  <header class="top">
    <div class="brand">
      <svg class="mark" viewBox="0 0 28 18" aria-hidden="true"><path fill="currentColor" d="M1 1h8l8 8-8 8H1l8-8zM12 1h6l8 8-8 8h-6l8-8z"/></svg>
      <div>
        <h1>ZD8 Display</h1>
        <p class="sub">Live dashboard and remote</p>
      </div>
    </div>
    <div class="tabs" role="tablist" aria-label="View">
      <button type="button" id="dashTab" class="tab" role="tab" aria-selected="true" aria-controls="dashPanel">
        <svg viewBox="0 0 20 20" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 15a7 7 0 0 1 14 0"/><path d="M10 15l4-5"/></svg>
        <span class="lt">Overview</span>
      </button>
      <button type="button" id="tachTab" class="tab" role="tab" aria-selected="false" aria-controls="tachPanel" tabindex="-1">
        <svg viewBox="0 0 20 20" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 16l6-9h9"/><path d="M6 16l5-7h6" stroke-width="1.2"/></svg>
        <span class="lt">Tach</span>
      </button>
      <button type="button" id="gameTab" class="tab" role="tab" aria-selected="false" aria-controls="gamePanel" tabindex="-1">
        <svg viewBox="0 0 20 20" aria-hidden="true"><path fill="currentColor" d="M10 1.5l2.2 6.3 6.3 2.2-6.3 2.2L10 18.5l-2.2-6.3L1.5 10l6.3-2.2z"/></svg>
        <span class="lt">Alcy1</span>
      </button>
      <button type="button" id="readingsTab" class="tab" role="tab" aria-selected="false" aria-controls="readingsPanel" tabindex="-1">
        <svg viewBox="0 0 20 20" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.6"><rect x="3" y="3" width="14" height="14"/><path d="M3 8h14M3 12.5h14M8.5 3v14"/></svg>
        <span class="lt">Readings</span>
      </button>
      <button type="button" id="settingsTab" class="tab" role="tab" aria-selected="false" aria-controls="settingsPanel" tabindex="-1">
        <svg viewBox="0 0 20 20" aria-hidden="true" fill="none" stroke="currentColor"><path d="M3 5h14M3 10h14M3 15h14" stroke-width="1.4"/><path d="M12 2.5v5M7 7.5v5M14 12.5v5" stroke-width="2.6"/></svg>
        <span class="lt">Settings</span>
      </button>
    </div>
    <button type="button" id="hudBtn" class="tab hud" aria-pressed="false" title="Mirror the Overview and Alcy1 for a windshield reflection (HUD)">
      <svg viewBox="0 0 20 20" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.6"><path d="M10 2v16" stroke-dasharray="2 2"/><path d="M8 5L3 10l5 5zM12 5l5 5-5 5z"/></svg>
      <span class="lt">HUD mirror</span>
    </button>
    <div class="connbox" title="Wi-Fi link between this phone and the display">
      <span class="ck"><svg class="ic" viewBox="0 0 14 14" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.3"><rect x="3.5" y=".8" width="7" height="12.4" rx="1"/><path d="M6 11h2"/></svg><span class="lt">Phone link</span></span>
      <span id="conn" class="chip">Connecting</span>
    </div>
    <div class="dstat" role="group" aria-label="Car data status" title="Car data as reported by the display">
      <span class="ck"><svg class="ic" viewBox="0 0 14 14" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.3"><path d="M1.5 9.5V7l1.6-3.6h7.8L12.5 7v2.5z"/><circle cx="4" cy="10.4" r="1.2"/><circle cx="10" cy="10.4" r="1.2"/></svg><span class="lt">Car data</span></span>
      <span id="dashLink" class="chip">—</span>
      <span id="dashSrc" class="chip">—</span>
      <span id="dashAge" class="dage" aria-live="polite"></span>
    </div>
  </header>

  <!-- ================= Dashboard ================= -->
  <section id="dashPanel" class="dash" role="tabpanel" aria-labelledby="dashTab" tabindex="0">

    <!-- Graph only; the RPM value is read out by #rpmT. -->
    <div id="tachT" class="tile tach nd" aria-hidden="true">
      <div id="rpmTrack" class="rtrack" data-zone="nd">
        <div id="rpmFill" class="rfill" data-frac=""></div>
        <div id="rpmTicks" class="rticks"></div>
      </div>
      <div id="tticks" class="tticks"></div>
    </div>

    <div id="rpmT" class="tile rpm nd" role="group" aria-labelledby="rpmL">
      <div class="th"><span id="rpmL" class="tl">Engine</span><span class="tu">rpm</span></div>
      <div class="tv"><span id="rpmV" class="big" aria-hidden="true">--</span></div>
      <span id="rpmS" class="sr">No data</span>
    </div>

    <div id="spdT" class="tile spd nd" role="group" aria-labelledby="spdL">
      <div class="th"><span id="spdL" class="tl">Speed</span><span class="tu">km/h</span></div>
      <div class="tv"><span id="spdV" class="big" aria-hidden="true">--</span></div>
      <span id="spdS" class="sr">No data</span>
    </div>

    <div id="fuelT" class="tile fuel nd" role="group" aria-labelledby="fuelL">
      <div class="th"><span id="fuelL" class="tl">Fuel</span><span class="tu">est. L</span></div>
      <div class="tv"><span id="fuelV" class="big" aria-hidden="true">--</span></div>
      <span id="fuelS" class="sr">No data</span>
    </div>

    <div id="gearT" class="tile gear nd" role="group" aria-labelledby="gearL">
      <div class="th"><span id="gearL" class="tl">Gear</span><span id="gearX" class="gx" aria-hidden="true">No data</span></div>
      <div class="tv"><span id="gearV" class="big" aria-hidden="true">--</span></div>
      <span id="gearS" class="sr">No data</span>
    </div>

    <div id="oilT" class="tile temp nd" role="group" aria-labelledby="oilL" data-band="nd">
      <span class="stripe" aria-hidden="true"></span>
      <div class="th"><span id="oilL" class="tl">Oil</span><span id="oilB" class="bw" aria-hidden="true">No data</span></div>
      <div class="tv"><span id="oilV" class="big" aria-hidden="true">--</span><span class="un" aria-hidden="true">°C</span></div>
      <span id="oilS" class="sr">No data</span>
    </div>

    <div id="coolT" class="tile temp nd" role="group" aria-labelledby="coolL" data-band="nd">
      <span class="stripe" aria-hidden="true"></span>
      <div class="th"><span id="coolL" class="tl">Coolant</span><span id="coolB" class="bw" aria-hidden="true">No data</span></div>
      <div class="tv"><span id="coolV" class="big" aria-hidden="true">--</span><span class="un" aria-hidden="true">°C</span></div>
      <span id="coolS" class="sr">No data</span>
    </div>

    <div class="peds">
      <div id="cluT" class="tile ped clu nd" role="group" aria-labelledby="cluL">
        <div class="th"><span id="cluL" class="tl">Clutch</span><span class="tu">pedal</span></div>
        <div class="tv"><span id="cluV" class="word" aria-hidden="true">--</span></div>
        <span class="pbar ghost" aria-hidden="true"></span>
        <span id="cluS" class="sr">No data</span>
      </div>
      <div id="brkT" class="tile ped nd" role="group" aria-labelledby="brkL">
        <div class="th"><span id="brkL" class="tl">Brake</span><span class="tu">kPa</span></div>
        <div class="tv"><span id="brkV" class="big" aria-hidden="true">--</span></div>
        <span class="pbar" aria-hidden="true"><i id="brkF"></i></span>
        <span id="brkS" class="sr">No data</span>
      </div>
      <div id="thrT" class="tile ped nd" role="group" aria-labelledby="thrL">
        <div class="th"><span id="thrL" class="tl">Throttle</span><span class="tu">%</span></div>
        <div class="tv"><span id="thrV" class="big" aria-hidden="true">--</span></div>
        <span class="pbar" aria-hidden="true"><i id="thrF"></i></span>
        <span id="thrS" class="sr">No data</span>
      </div>
    </div>

    <div id="dashBanner" class="banner">
      <p id="dashMsg" class="bt">Contacting the display…</p>
      <p id="dashHint" class="bh"></p>
      <button type="button" id="dashRetry" class="retry" hidden>Retry now</button>
    </div>
    <p id="dashLive" class="sr" role="status" aria-live="polite"></p>
  </section>

  <!-- ================= Tach (v0.5.0) ================= -->
  <section id="tachPanel" class="tachp" role="tabpanel" aria-labelledby="tachTab" hidden>
    <iframe id="tachFrame" title="Tach, as on the display" src="about:blank"></iframe>
  </section>

  <!-- ================= Alcy1 ================= -->
  <section id="gamePanel" class="game" role="tabpanel" aria-labelledby="gameTab" hidden>
    <div id="gameBox" class="gbox stale">
      <canvas id="gameCv" width="320" height="170" role="img" aria-label="Alcy1 shift game, as on the display"></canvas>
    </div>
    <p id="gameNote" class="gnote" role="status" aria-live="polite"></p>
  </section>

  <!-- ================= Readings ================= -->
  <section id="readingsPanel" class="readings" role="tabpanel" aria-labelledby="readingsTab" hidden>
    <div class="rhead">
      <p id="readMsg" class="msg" role="status" aria-live="polite"></p>
      <span id="readOmitted" class="romit" hidden></span>
      <span id="readAge" class="rage"></span>
    </div>
    <details id="rawBox" class="card rawbox">
      <summary><span class="label">Raw CAN frames</span><span id="rawCount" class="rage">—</span></summary>
      <div class="rawwrap">
        <table class="raw">
          <caption class="sr">Raw CAN frames received by the display, with source age</caption>
          <thead><tr><th scope="col">ID</th><th scope="col">Flags</th><th scope="col">DLC</th><th scope="col">Data</th><th scope="col">Age</th><th scope="col">Catalog</th></tr></thead>
          <tbody id="rawBody"></tbody>
        </table>
      </div>
      <p id="rawEmpty" class="rempty"></p>
    </details>
    <div id="readGroups" class="rgroups"></div>
    <p id="readLive" class="sr" role="status" aria-live="polite"></p>
  </section>

  <!-- ================= Settings (original remote) ================= -->
  <section id="settingsPanel" class="settings" role="tabpanel" aria-labelledby="settingsTab" hidden>
    <div class="col">
      <section class="sec" aria-labelledby="pageH">
        <div class="sechead"><h2 id="pageH" class="label">Screen page</h2></div>
        <div class="pages" role="group" aria-labelledby="pageH">
          <button type="button" class="page" data-page="overview" aria-pressed="false" disabled>
            <svg class="thumb" viewBox="0 0 64 34" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.2">
              <rect x=".6" y=".6" width="62.8" height="32.8"/>
              <path d="M5 7h24v12H5z" fill="currentColor" stroke="none"/>
              <path d="M44 6h11l3 3v12H44z"/>
              <path d="M5 24.5h53" stroke-width="2.4" stroke-dasharray="2.6 1"/>
              <path d="M5 29.5h23M35 29.5h23"/>
            </svg>
            <span class="pt"><span class="pn">Overview</span><span class="pd">Speed, RPM, gear, oil and coolant</span></span>
            <span class="ps"></span>
          </button>
          <button type="button" class="page" data-page="gear" aria-pressed="false" disabled>
            <svg class="thumb" viewBox="0 0 64 34" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.2">
              <rect x=".6" y=".6" width="62.8" height="32.8"/>
              <path d="M5 5v24" stroke-width="2" stroke-dasharray="2 1.6"/>
              <path d="M13 5h14l-3 24H10z" fill="currentColor" stroke="none"/>
              <path d="M35 9h23" stroke-width="3"/>
              <path d="M35 14.5h23" stroke-width="1.6" stroke-dasharray="1.6 .8"/>
              <path d="M43 23h15" stroke-width="3"/>
            </svg>
            <span class="pt"><span class="pn">Gear</span><span class="pd">Large gear with RPM and speed</span></span>
            <span class="ps"></span>
          </button>
          <button type="button" class="page" data-page="tach" aria-pressed="false" disabled>
            <svg class="thumb" viewBox="0 0 64 34" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.2">
              <rect x=".6" y=".6" width="62.8" height="32.8"/>
              <path d="M8 28l11-17h37" stroke-width="3"/>
              <path d="M13 28l9-13h30" stroke-dasharray="2 1"/>
            </svg>
            <span class="pt"><span class="pn">Tach</span><span class="pd">Rpm bar, shift lights, gear and speed</span></span>
            <span class="ps"></span>
          </button>
          <button type="button" class="page" data-page="raijin" aria-pressed="false" disabled>
            <svg class="thumb" viewBox="0 0 64 34" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.2">
              <rect x=".6" y=".6" width="62.8" height="32.8"/>
              <path d="M32 5l2.7 9.3L44 17l-9.3 2.7L32 29l-2.7-9.3L20 17l9.3-2.7z" fill="currentColor" stroke="none"/>
            </svg>
            <span class="pt"><span class="pn">Alcy1</span><span class="pd">Alcy1 shift game screen</span></span>
            <span class="ps"></span>
          </button>
        </div>
      </section>
    </div>

    <div class="col">
      <section class="card sec" aria-labelledby="brH">
        <div class="sechead">
          <h2 id="brH" class="label">Screen brightness</h2>
          <span id="brState" class="bstate">Unknown</span>
        </div>
        <div class="bval" aria-hidden="true">
          <span id="brNum" class="num">--</span><span class="of">/ 16</span><span id="brTo" class="to"></span>
        </div>
        <div class="bctl">
          <button type="button" id="brDown" class="step" aria-label="One step dimmer" disabled>
            <svg viewBox="0 0 20 20" aria-hidden="true"><path d="M3 10h14" stroke="currentColor" stroke-width="2.4" fill="none"/></svg>
          </button>
          <div id="slider" class="slider off">
            <input id="brRange" type="range" min="1" max="16" step="1" value="1" aria-labelledby="brH" aria-describedby="brState" disabled>
            <div id="segs" class="segs" aria-hidden="true"></div>
            <div id="knob" class="knob" aria-hidden="true"></div>
          </div>
          <button type="button" id="brUp" class="step" aria-label="One step brighter" disabled>
            <svg viewBox="0 0 20 20" aria-hidden="true"><path d="M3 10h14M10 3v14" stroke="currentColor" stroke-width="2.4" fill="none"/></svg>
          </button>
        </div>
      </section>

      <section class="card sec" aria-labelledby="dataH">
        <h2 id="dataH" class="label">Display data</h2>
        <div class="rows">
          <div class="row"><span class="k">Car data link</span><span id="linkV" class="chip">—</span></div>
          <div class="row"><span class="k">Source</span><span id="srcV" class="chip">—</span></div>
        </div>
      </section>
    </div>

    <footer class="foot">
      <p id="note" class="msg" role="status" aria-live="polite"></p>
      <p id="age"></p>
      <button type="button" id="retry" class="retry" hidden>Retry now</button>
      <p class="legend" aria-hidden="true"><span class="sw c"></span>Confirmed by the display<span class="sw p"></span>Change being sent</p>
    </footer>
  </section>
</main>

<script src="/can-replay.js"></script>
<script>
(() => {
  'use strict';

  const PAGES = { overview: 'Overview', gear: 'Gear', raijin: 'Alcy1', tach: 'Tach' };
  const SOURCES = {
    gateway: ['Car gateway', ''],
    usb: ['USB bench replay', 'note'],
    demo: ['Demo data', 'warn'],
  };
  const LINKS = {
    waiting: ['Waiting for data', ''],
    live: ['Live', 'ok'],
    loss: ['Packet loss', 'warn'],
    stale: ['Stale', 'warn'],
    lost: ['No link', 'bad'],
  };
  const DASH_LINK = { waiting: 'Waiting', live: 'Live', loss: 'Loss', stale: 'Stale', lost: 'No link' };
  const DASH_SRC = { gateway: 'Gateway', usb: 'Bench', demo: 'Demo' };
  const TELEM_NUM = ['rpm', 'speedKmh', 'throttlePct', 'brakeKpa', 'oilC', 'coolantC'];

  const POLL_MS = 1500;           // Settings tab cadence
  const POLL_TIMEOUT_MS = 3500;
  const DASH_POLL_MS = 250;       // Dashboard cadence, about 4 Hz, one request at a time
  const DASH_TIMEOUT_MS = 1500;
  const MIN_GAP_MS = 40;
  const TELEM_HOLD_MS = 1500;     // phone-side cut-off: no valid reply this long -> blank values
  const CONTROL_TIMEOUT_MS = 4000;
  const BACKOFF_MAX_MS = 8000;
  const SEND_GAP_MS = 60;
  const MAX_REPLY = 2048;
  const NOTE_MS = 7000;
  const TAB_KEY = 'zd8.remote.tab';
  const HUD_KEY = 'zd8.remote.hud';
  const TABS = ['dash', 'tach', 'game', 'readings', 'settings'];

  // Alcy1: polled only while that tab is shown, one request at a time.
  const GAME_POLL_MS = 100;       // about 10 replies a second
  const GAME_TIMEOUT_MS = 1500;
  const GAME_HOLD_MS = 1500;      // no valid game reply this long -> dim the screen
  const GAME_MAX_REPLY = 4096;
  const GAME_FRAME_MS = 50;       // the LCD's 20 Hz frame clock; blinks and result animations count these
  const GAME_LINK = { waiting: 'WAIT', live: 'LIVE', loss: 'LOSS', stale: 'STALE', lost: 'LOST' };
  const GAME_PHASE = { idle: 'IDLE', armed: 'ARMED', seek: 'SEEK', pending: 'PEND' };
  const GAME_TAG = { '': '', held: 'HELD', can: 'CAN', disagree: 'CAN' };
  const GAME_RANK = ['K', 'T', 'R', 'L', 'M', 'X'];   // PERFECT GREAT GOOD MISS OVER-REV NO SCORE
  const GAME_LIMITS = { history: 32, scoreCap: 999999, countCap: 65535 };

  // Readings: polled only while that tab is shown, one request at a time.
  const READ_POLL_MS = 120;       // Fast channels expire at 200 ms. Wait after each completed reply.
  const READ_TIMEOUT_MS = 2000;
  const READ_HOLD_MS = 1500;      // no valid readings reply this long -> clear the page
  const READ_MAX_REPLY = 32768;
  const MAX_ROWS = 128;
  // Presentation grouping only; meaning comes from the CanReplay catalog labels.
  const SECTIONS = [
    ['drive', 'Engine and drivetrain', ['040', '241', '228']],
    ['motion', 'Speed and chassis', ['139', '143', '138', '13b', '13c']],
    ['temp', 'Temperatures and fuel', ['345', '393']],
    ['body', 'Lights and body', ['390', '3ae', '3ac', '651', '652']],
    ['climate', 'Climate', ['041', '2d2']],
    ['info', 'Clock and tyres', ['6b1', '6e2']],
    ['events', 'Mode events and counters', ['328', '321', '3a2', '68d', '660']],
    ['other', 'Other catalog signals', []],
  ];
  const KEY_SECTION = { air: 'temp' };
  const DIGITS = { rpm: 0, '%': 1, 'km/h': 1, bar: 1, '°': 1, '°/s': 1, g: 2, '°C': 1 };

  // Display choices: continuous fill 0-8000 RPM, yellow from 6000, red from 7250 (90.625 %).
  const RPM_MAX = 8000, RPM_YEL = 6000, RPM_RED = 7250;
  const FUEL_MAX_L = 50;
  const BRAKE_FULL_KPA = 7500;    // provisional 75 bar full scale
  const OIL_BANDS = [80, 120, 130];
  const COOL_BANDS = [80, 105, 115];


  // ---------- Alcy1 renderer ----------
  // The display runs the scorer. This tab draws its state with the Alcy1 page's own
  // renderer, copied verbatim from tools/alcy1-shift-game.html (a test keeps it identical).
  const Alcy1 = (() => {
const RATIOS = [0, 3.626, 2.189, 1.541, 1.213, 1.000, 0.767];
const REV_RATIO = 3.437, FINAL = 4.100;
const CIRC = Math.PI * (18 * 0.0254 + 2 * 0.215 * 0.40);   // 215/40R18 nominal
const clamp = (x, a, b) => x < a ? a : x > b ? b : x;
function targetRpm(kmh, g) {
  if (!(kmh >= 0) || g < 1 || g > 6) return NaN;
  return kmh / 3.6 * 60 / CIRC * FINAL * RATIOS[g];
}
function mulberry32(a) { return function () { a |= 0; a = a + 0x6D2B79F5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
const RANKS = {
  K:{ name:'PERFECT', col:'#ffd500', pts:100 }, T:{ name:'GREAT', col:'#3ddc84', pts:60 },
  R:{ name:'GOOD', col:'#ffffff', pts:25 },     L:{ name:'MISS', col:'#8b8f96', pts:0 },
  M:{ name:'OVER-REV', col:'#c8323c', pts:0 },  X:{ name:'NO SCORE', col:'#5a5d62', pts:0 },
};
const SC = { CEIL:7000, DEADBAND:120 };
/* ============================================================================
   5. Renderer — 320×170. Fonts would ship as TFT_eSPI smooth fonts in flash.
   ============================================================================ */
const FONT = '"Barlow", "Arial Narrow", sans-serif';
const K = { bg:'#000000', bar:'#0b0f0d', line:'#26282b', dim:'#5a5d62', grey:'#8b8f96', white:'#ffffff', cyan:'#ffffff',
  yellow:'#ffd500', green:'#3ddc84', amber:'#ffd500', red:'#c8323c', purple:'#8b8f96', blue:'#3ddc84', ink:'#000000', ghost:'#141816', ice:'#ffffff' };
function txt(c, s, x, y, px, col, align = 'left', w = 700) {
  c.font = `${w} ${px}px ${FONT}`; c.fillStyle = col; c.textBaseline = 'alphabetic';
  if (!String(s).includes('▼')) { c.textAlign = align; c.fillText(s, x, y); return; }
  // Barlow has no ▼, so draw it as a triangle rather than borrow a glyph from another font.
  const parts = s.split('▼'), adv = px * .74;
  let at = x - (align === 'left' ? 0 : (parts.reduce((n, p) => n + c.measureText(p).width, 0) + adv * (parts.length - 1)) / (align === 'center' ? 2 : 1));
  c.textAlign = 'left';
  parts.forEach((p, i) => { if (i) { tri(c, at + px * .06, y - px * .66, px * .62, true, col); at += adv; } c.fillText(p, at, y); at += c.measureText(p).width; });
}
const SEG = { 0:'abcdef', 1:'bc', 2:'abged', 3:'abgcd', 4:'fgbc', 5:'afgcd', 6:'afgedc', 7:'abc', 8:'abcdefg', 9:'abcdfg', '-':'g', ' ':'' };
function seg7(c, ch, x, y, w, h, t, on, off) {
  const segs = SEG[ch] ?? '', hh = h / 2, g = Math.max(1, t * 0.25);
  const R = { a:[x + t * .5 + g, y, w - t - 2 * g, t], d:[x + t * .5 + g, y + h - t, w - t - 2 * g, t], g:[x + t * .5 + g, y + hh - t / 2, w - t - 2 * g, t],
    f:[x, y + t * .5 + g, t, hh - t - g], b:[x + w - t, y + t * .5 + g, t, hh - t - g], e:[x, y + hh + t * .5, t, hh - t - g], c:[x + w - t, y + hh + t * .5, t, hh - t - g] };
  for (const k of 'abcdefg') { const lit = segs.includes(k); if (!lit && !off) continue; c.fillStyle = lit ? on : off; const r = R[k]; c.fillRect(Math.round(r[0]), Math.round(r[1]), Math.round(r[2]), Math.round(r[3])); }
}
function bolt(c, x, y, w, h, col) {
  // Four-point star (Alcy1 mark), drawn in the same box the old bolt used.
  const cx = x + w / 2, cy = y + h / 2, R = Math.min(w, h) / 2 + 1, r = R * 0.32;
  c.fillStyle = col; c.beginPath();
  for (let i = 0; i < 8; i++) { const a = -Math.PI / 2 + i * Math.PI / 4, d = i % 2 ? r : R; c.lineTo(cx + Math.cos(a) * d, cy + Math.sin(a) * d); }
  c.closePath(); c.fill();
}
function zig(c, x0, y0, x1, y1, seed, amp, col, lw) {
  // Straight light streak with small twinkles (replaces the lightning zig-zag).
  const rnd = mulberry32(seed); c.strokeStyle = col; c.lineWidth = lw; c.beginPath(); c.moveTo(x0, y0); c.lineTo(x1, y1); c.stroke();
  c.fillStyle = col;
  for (let i = 1; i < 4; i++) { const p = i / 4 + (rnd() - .5) * .1, px = x0 + (x1 - x0) * p, py = y0 + (y1 - y0) * p, k = 1 + amp * .12 * rnd();
    c.fillRect(Math.round(px - k), Math.round(py), Math.round(2 * k), 1); c.fillRect(Math.round(px), Math.round(py - k), 1, Math.round(2 * k)); }
}
function tri(c, x, y, s, down, col) { c.fillStyle = col; c.beginPath(); if (down) { c.moveTo(x, y); c.lineTo(x + s, y); c.lineTo(x + s / 2, y + s * .8); } else { c.moveTo(x, y + s * .8); c.lineTo(x + s, y + s * .8); c.lineTo(x + s / 2, y); } c.closePath(); c.fill(); }
function rr(c, x, y, w, h, r) { c.beginPath(); if (c.roundRect) c.roundRect(x, y, w, h, r); else c.rect(x, y, w, h); }
function proxCol(err) { return err <= 150 ? K.green : err <= 400 ? K.yellow : K.purple; }

function render(c, d) {
  const v = d.view; if (!v) return;
  const fr = d.frame;
  c.fillStyle = K.bg; c.fillRect(0, 0, 320, 170);
  drawTop(c, v, d, fr); drawLeft(c, v, fr); drawRight(c, v, d, fr); drawFeedback(c, v, d, fr); drawHistory(c, d);
}
function drawTop(c, v, d, fr) {
  const s = d.ses;
  c.fillStyle = K.bar; c.fillRect(0, 0, 320, 16);
  bolt(c, 4, 2, 8, 12, K.yellow); txt(c, 'ALCY1', 15, 12, 11, K.yellow);
  const n = Math.min(s.combo, 8);
  for (let i = 0; i < 8; i++) {
    let col = '#202321';
    if (i < n) col = n >= 8 ? (fr % 2 ? K.white : K.yellow) : i < 3 ? K.cyan : i < 6 ? K.green : K.yellow;
    c.fillStyle = col; c.fillRect(66 + i * 8, 5, 6, 6);
  }
  if (s.combo >= 2) txt(c, '×' + Math.min(s.combo, 8), 134, 12, 11, n >= 8 ? K.yellow : K.white);
  const capped = s.score >= d.L.scoreCap;
  txt(c, s.shown.toLocaleString('en-US'), 298, 12, 13, capped ? K.yellow : K.white, 'right');
  if (capped) txt(c, 'MAX', 236, 12, 9, K.yellow, 'right');
  const lc = v.link === 'LIVE' ? K.green : v.link === 'LOSS' || v.link === 'STALE' ? K.amber : v.link === 'WAIT' ? K.grey : K.red;
  if (!(v.link === 'LOST' && fr % 10 >= 5)) { c.fillStyle = lc; c.beginPath(); c.arc(310, 8, 3.5, 0, 7); c.fill(); }
  if (s.combo >= 4) { c.globalAlpha = .55 + .45 * ((fr >> 1) % 2); zig(c, 0, 16, 320, 16, (fr >> 1) * 7 + 3, 5, s.combo >= 8 ? K.yellow : K.cyan, 1); c.globalAlpha = 1; }
}
function drawLeft(c, v, fr) {
  const bar = (x, frac, col, unknown) => {
    c.fillStyle = '#171918'; c.fillRect(x, 21, 4, 106);
    if (unknown) { c.fillStyle = K.dim; for (let y = 21; y < 127; y += 6) c.fillRect(x, y, 4, 2); return; }
    const h = Math.round(106 * clamp(frac, 0, 1)); c.fillStyle = col; c.fillRect(x, 127 - h, 4, h);
  };
  bar(3, v.clu === 1 ? 1 : 0, K.amber, v.clu === null);
  if (v.clu === 0) { c.fillStyle = K.green; c.fillRect(3, 124, 4, 3); }
  bar(8, v.kpa === null ? 0 : v.kpa / 12800, K.red, v.kpa === null);
  bar(13, v.ped === null ? 0 : v.ped / 100, K.blue, v.ped === null);
  if (/^[1-6]$/.test(v.gear)) seg7(c, v.gear, 32, 22, 38, 60, 8, v.gearDim ? '#606864' : K.white, K.ghost);
  else if (v.gear === 'R') txt(c, 'R', 51, 81, 64, K.amber, 'center');
  else seg7(c, ' ', 32, 22, 38, 60, 8, K.dim, K.ghost); // neutral and between gears: unlit, no flashing
  if (v.gearTag) txt(c, v.gearTag, 51, 94, 9, v.gearTag.startsWith('CAN ') ? K.amber : K.grey, 'center');
  txt(c, v.kmh === null ? '--' : String(Math.round(v.kmh)), 51, 119, 24, v.kmh === null ? K.dim : K.white, 'center');
  txt(c, 'km/h', 51, 129, 9, K.grey, 'center');
  c.fillStyle = K.line; c.fillRect(87, 19, 1, 112);
}
function drawRight(c, v, d, fr) {
  let st = 'DRIVE', sc = K.grey, sub = '';
  if (v.link === 'WAIT') { st = 'WAITING'; sc = K.amber; sub = 'no telemetry yet'; }
  else if (v.link === 'LOST') { st = 'NO LINK'; sc = K.red; sub = 'gateway silent > 3 s'; }
  else if (v.link === 'STALE') { st = 'STALE DATA'; sc = K.amber; sub = 'rpm or speed too old'; }
  else if (v.phase === 'ARMED') { st = 'CLUTCH'; sc = K.amber; sub = v.money ? 'down target over 7000' : 'match the note'; }
  else if (v.phase === 'SEEK') { st = 'SYNC'; sc = K.cyan; sub = 'reading the lock'; }
  else if (v.phase === 'PEND') { st = 'LOCKING'; sc = K.cyan; sub = 'waiting for CAN gear'; }
  else if (v.gear === 'N') { st = 'COAST'; sc = K.green; sub = 'neutral'; }
  else if (v.gear === 'R') { st = 'REVERSE'; sc = K.amber; }
  if (v.phase === 'ARMED' && fr % 4 < 2) { c.fillStyle = K.amber; c.beginPath(); c.arc(95, 26.5, 2.5, 0, 7); c.fill(); }
  txt(c, st, v.phase === 'ARMED' ? 101 : 93, 31, 13, sc);
  if (sub) txt(c, sub, 93, 42, 9, K.dim);
  const rs = v.rpm === null ? '----' : String(Math.round(v.rpm)).padStart(4, ' ');
  const rc = v.rpm === null ? K.dim : v.rpm >= SC.CEIL ? K.red : K.white;
  for (let k = 0; k < 4; k++) seg7(c, rs[k], 252 + k * 16, 20, 13, 22, 3, rc, K.ghost);
  if (d.ui) drawOverlay(c, v, d, fr); else { drawLane(c, v, fr); drawChips(c, v, fr); }
}
const LX0 = 96, LX1 = 314, LR0 = 1000, LR1 = 7500;
const lx = r => LX0 + (clamp(r, LR0, LR1) - LR0) / (LR1 - LR0) * (LX1 - LX0);
function drawLane(c, v, fr) {
  const y0 = 57, y1 = 84, armed = v.clu === 1;
  c.fillStyle = armed ? '#131514' : '#0e0f0e'; c.fillRect(LX0 - 2, y0, LX1 - LX0 + 4, y1 - y0);
  if (armed) { c.strokeStyle = K.amber; c.lineWidth = 1; c.strokeRect(LX0 - 2.5, y0 - .5, LX1 - LX0 + 5, y1 - y0 + 1); }
  const xr = lx(SC.CEIL); c.save(); c.beginPath(); c.rect(xr, y0, LX1 + 2 - xr, y1 - y0); c.clip(); c.strokeStyle = '#56161a'; c.lineWidth = 1;
  for (let x = xr - 30; x < LX1 + 30; x += 5) { c.beginPath(); c.moveTo(x, y1); c.lineTo(x + 27, y0); c.stroke(); } c.restore();
  for (let k = 1; k <= 7; k++) { const x = Math.round(lx(k * 1000)); c.fillStyle = '#313633'; c.fillRect(x, y1 - 4, 1, 4); txt(c, String(k), x, 94, 9, '#565d59', 'center', 600); }
  if (v.kmh !== null && v.kmh >= 5) {
    for (let g = 1; g <= 6; g++) {
      if (v.ref && (g === v.ref - 1 || g === v.ref + 1)) continue;
      const tr = targetRpm(v.kmh, g); if (!(tr >= LR0 && tr <= LR1)) continue;
      const x = Math.round(lx(tr)); const cur = g === v.ref;
      c.fillStyle = cur ? '#ffffff' : '#3c413f'; c.fillRect(x, y0, 1, cur ? y1 - y0 : 5);
      txt(c, String(g), x, 54, 9, cur ? '#ffffff' : '#4d5451', 'center', 600);
    }
  }
  for (const t of [v.down, v.up]) {
    if (!t) continue;
    const over = t.rpm > LR1, x = Math.round(lx(t.rpm)), high = t.rpm > SC.CEIL;
    const err = v.rpm === null ? 9999 : Math.abs(v.rpm - t.rpm);
    let col = high ? K.red : armed ? proxCol(err) : '#5e6662';
    if (armed && !high && err > 150) { const per = err <= 400 ? 4 : 8; if (fr % per >= per / 2) col = '#343937'; }
    if (high && fr % 8 >= 4) col = '#6e1c21';
    c.fillStyle = col; c.fillRect(x - 3, y0 + 2, 6, y1 - y0 - 4);
    if (armed && !high && err <= 150) { c.globalAlpha = .35; c.fillRect(x - 6, y0, 12, y1 - y0); c.globalAlpha = 1; }
    const isDown = t === v.down;
    tri(c, x - 4 - (over ? 6 : 0), 45, 8, isDown, col); txt(c, String(t.g), x + 6 - (over ? 6 : 0), 53, 11, col, 'left');
  }
  if (v.rpm !== null) {
    const xe = Math.round(lx(v.rpm));
    const grd = c.createLinearGradient(LX0, 0, xe, 0); grd.addColorStop(0, '#222524'); grd.addColorStop(1, '#59615d');
    c.fillStyle = grd; c.fillRect(LX0, 73, Math.max(0, xe - LX0), 9);
    c.fillStyle = '#ffffff55'; c.fillRect(xe - 3, y0 - 2, 7, y1 - y0 + 4);
    c.fillStyle = v.rpm >= SC.CEIL ? K.red : K.cyan; c.fillRect(xe - 1, y0 - 3, 3, y1 - y0 + 6);
  }
}
function drawChips(c, v, fr) {
  const one = (x, t, down) => {
    const y = 99, w = 110, h = 30, armed = v.clu === 1;
    if (!t || v.rpm === null) {
      rr(c, x + .5, y + .5, w - 1, h - 1, 4); c.strokeStyle = K.line; c.lineWidth = 1; c.stroke();
      tri(c, x + 8, y + 10, 10, down, K.dim); txt(c, t ? String(t.g) : '', x + 21, y + 21, 16, K.dim); txt(c, '----', x + w - 8, y + 22, 18, K.dim, 'right'); return;
    }
    const err = Math.abs(v.rpm - t.rpm), high = t.rpm > SC.CEIL;
    let col = high ? K.red : proxCol(err), solid = (armed || high) && col !== K.purple;
    if (armed && !high && err > 150) { const per = err <= 400 ? 4 : 8; if (fr % per >= per / 2) solid = false; }
    if (high && armed && fr % 8 >= 4) col = '#7e2026';
    rr(c, x + .5, y + .5, w - 1, h - 1, 4);
    let ink;
    if (solid) { c.fillStyle = col; c.fill(); ink = high ? K.white : K.ink; }
    else { c.strokeStyle = armed ? col : '#313633'; c.lineWidth = armed ? 2 : 1; c.stroke(); ink = armed ? col : '#ffffff'; }
    tri(c, x + 8, y + 10, 10, down, ink); txt(c, String(t.g), x + 21, y + 21, 16, ink);
    txt(c, high ? 'HIGH' : String(Math.round(t.rpm)), x + w - 8, y + 22, 18, ink, 'right');
  };
  one(92, v.down, true); one(208, v.up, false);
}
function drawOverlay(c, v, d, fr) {
  const u = d.ui, r = u.rec, f = Math.max(0, Math.floor((d.now - u.at) / 50));
  const X0 = 90, Y0 = 46, W = 230, H = 84, cx = X0 + W / 2;
  if (u.kind === 'nocall') {
    c.fillStyle = f < 1 ? '#2d312f' : '#0c0d0d'; c.fillRect(X0, Y0, W, H);
    c.strokeStyle = K.grey; c.lineWidth = 1; c.setLineDash([4, 3]); c.strokeRect(X0 + 1.5, Y0 + 1.5, W - 3, H - 3); c.setLineDash([]);
    txt(c, 'NO SCORE', cx, Y0 + 34, 26, K.grey, 'center');
    txt(c, r.reason, cx, Y0 + 54, 13, K.white, 'center');
    txt(c, `${r.fromLabel}›${r.to || '?'}  ·  not scored`, cx, Y0 + 74, 11, K.dim, 'center');
    return;
  }
  const R = RANKS[r.rank];
  let bg = '#090a0a';
  if (f === 0) bg = r.rank === 'K' || r.rank === 'T' ? '#f5ffff' : R.col; else if (f === 1) bg = R.col;
  if (r.rank === 'M' && f > 1 && (f >> 2) % 2) bg = '#330d0f';
  c.fillStyle = bg; c.fillRect(X0, Y0, W, H);
  c.strokeStyle = R.col; c.lineWidth = 2; c.strokeRect(X0 + 1, Y0 + 1, W - 2, H - 2);
  if (r.rank === 'K' && f < 7) {
    c.globalAlpha = f < 4 ? 1 : .5;
    zig(c, X0 + 18, Y0 + 2, X0 + 34, Y0 + H - 2, 11 + f, 14, K.yellow, 3); zig(c, X0 + W - 18, Y0 + 2, X0 + W - 36, Y0 + H - 2, 29 + f, 14, K.yellow, 3);
    zig(c, X0 + 18, Y0 + 2, X0 + 34, Y0 + H - 2, 11 + f, 14, K.white, 1); zig(c, X0 + W - 18, Y0 + 2, X0 + W - 36, Y0 + H - 2, 29 + f, 14, K.white, 1);
    c.globalAlpha = 1;
  }
  const size = f <= 2 ? 34 : f === 3 ? 32 : 30;
  const shake = r.rank === 'L' && f >= 2 && f < 8 ? (f % 2 ? 3 : -3) : 0;
  txt(c, R.name, cx + shake, Y0 + 36, r.rank === 'M' ? Math.min(size, 28) : size, f <= 1 ? K.ink : R.col, 'center');
  if (r.rank === 'M') txt(c, `▼${r.to} TARGET ${Math.round(r.tgtLock)} > ${SC.CEIL}`, cx, Y0 + 57, 13, K.white, 'center');
  else {
    txt(c, `SYNC ${r.sync}%`, X0 + 9, Y0 + 58, 15, K.white);
    const gp = Math.round(r.gap), gs = (gp >= 0 ? '+' : '−') + Math.abs(gp) + (gp >= 0 ? ' HI' : ' LO');
    txt(c, gs, X0 + W - 9, Y0 + 58, 15, Math.abs(gp) <= SC.DEADBAND ? K.green : gp >= 0 ? K.amber : K.blue, 'right');
  }
  txt(c, `${r.fromLabel}›${r.to}`, X0 + 9, Y0 + 77, 13, K.grey);
  const sealed = r.sealed, flying = sealed && u.sealedAt && r.pts > 0 && (d.now - u.sealedAt) / 50 < 7;
  let pts = r.pts > 0 ? `+${r.pts}` : (r.rank === 'L' || r.rank === 'M') ? 'COMBO BREAK' : '+0';
  if (!flying) txt(c, pts, X0 + W - 52, Y0 + 77, 13, sealed ? (r.pts > 0 ? K.yellow : K.purple) : K.dim, 'right');
  if (r.pts > 0 && r.mult > 1) txt(c, '×' + r.mult, X0 + W - 48, Y0 + 77, 11, sealed ? K.yellow : K.dim);
  const sx = X0 + W - 14, sy = Y0 + 73;
  c.lineWidth = 2;
  if (sealed) { c.fillStyle = K.yellow; c.beginPath(); c.arc(sx, sy, 5, 0, 7); c.fill(); }
  else { c.strokeStyle = K.dim; c.beginPath(); c.arc(sx, sy, 5, 0, 7); c.stroke(); c.strokeStyle = K.cyan; c.beginPath(); c.arc(sx, sy, 5, f * .9, f * .9 + 1.6); c.stroke(); }
  if (sealed && u.sealedAt && r.pts > 0) {
    const k = (d.now - u.sealedAt) / 50;
    if (k < 7) { const p = k / 7; txt(c, '+' + r.pts, X0 + W - 70 + (270 - (X0 + W - 70)) * p, Y0 + 77 + (12 - (Y0 + 77)) * p, 12, K.yellow, 'center'); }
  }
}
function drawFeedback(c, v, d, fr) {
  const y = 133, s = d.ses;
  c.fillStyle = K.line; c.fillRect(0, y - 1, 320, 1);
  if (v.link === 'LOST' || v.link === 'STALE' || v.link === 'WAIT') {
    c.fillStyle = v.link === 'LOST' ? '#270a0c' : '#282100'; c.fillRect(0, y, 320, 20);
    txt(c, v.link === 'LOST' ? 'NO LINK · nothing is scored' : v.link === 'WAIT' ? 'WAITING FOR GATEWAY' : 'DATA STALE · shifts not scored', 160, y + 14, 12, v.link === 'LOST' ? K.red : K.amber, 'center');
    return;
  }
  if (v.money && v.clu === 1) {
    const on = (fr >> 1) % 2; c.fillStyle = on ? K.red : '#421014'; c.fillRect(0, y, 320, 20);
    txt(c, `OVER-REV  ▼${v.down.g} = ${Math.round(v.down.rpm)} RPM  · NO SHIFT`, 160, y + 15, 13, K.white, 'center'); return;
  }
  const last = s.histN ? s.hist[(s.histN - 1) % d.L.history] : null;
  if (last) {
    const R = RANKS[last.rank];
    txt(c, 'LAST', 4, y + 14, 9, K.dim);
    txt(c, R.name, 30, y + 14, 12, R.col);
    c.font = `700 12px ${FONT}`; const w = c.measureText(R.name).width;
    txt(c, `${last.from}›${last.to || '?'}${last.rank !== 'X' && last.rank !== 'M' ? '  ' + last.sync + '%' : ''}`, 36 + w, y + 14, 11, K.grey);
  } else txt(c, 'BLIP THE DOWNSHIFTS · EASE THE UPSHIFTS', 4, y + 14, 10, K.dim);
  let chip = null;
  if (v.oil !== null && v.oil < 60) chip = [`OIL ${v.oil}° COLD`, K.amber];
  else if ((v.oil !== null && v.oil > 125) || (v.cool !== null && v.cool > 105)) chip = [v.oil > 125 ? `OIL ${v.oil}° HOT` : `COOL ${v.cool}° HOT`, K.red];
  if (chip) { c.font = `700 10px ${FONT}`; const w = c.measureText(chip[0]).width + 10; rr(c, 316 - w, y + 4, w, 13, 3); c.fillStyle = chip[1]; c.fill(); txt(c, chip[0], 316 - w / 2, y + 14, 10, K.ink, 'center'); }
  else if (s.shifts) txt(c, `AVG ${Math.round(s.syncSum / s.shifts)}% · ${s.shifts >= d.L.countCap ? s.shifts + '+' : s.shifts} · BEST ×${Math.min(s.best, 8)}`, 316, y + 14, 10, K.grey, 'right');
}
function drawHistory(c, d) {
  const s = d.ses, cap = d.L.history, y = 155;
  for (let k = 0; k < 8; k++) {
    const x = 1 + k * 40, idx = s.histN - 8 + k;
    if (idx < 0 || idx < s.histN - cap) { rr(c, x + .5, y + .5, 37, 13, 3); c.strokeStyle = '#1b1d1c'; c.lineWidth = 1; c.stroke(); continue; }
    const h = s.hist[idx % cap], R = RANKS[h.rank];
    rr(c, x, y, 38, 14, 3); c.fillStyle = h.rank === 'X' ? '#2d312f' : R.col; c.fill();
    if (h.rank === 'K') bolt(c, x + 2, y + 2, 6, 10, K.ink);
    txt(c, `${h.from}›${h.to || '?'}`, x + 21, y + 11, 10, h.rank === 'X' ? K.grey : h.rank === 'M' ? K.white : K.ink, 'center');
    if (k === 7) { rr(c, x - .5, y - .5, 39, 15, 3); c.strokeStyle = K.white; c.lineWidth = 1; c.stroke(); }
  }
}

return { draw: render, targetRpm: targetRpm, ceil: SC.CEIL };
  })();

  const has = (o, k) => Object.prototype.hasOwnProperty.call(o, k);
  const $ = (id) => document.getElementById(id);

  const el = {
    app: $('app'), conn: $('conn'), link: $('linkV'), src: $('srcV'),
    num: $('brNum'), to: $('brTo'), bstate: $('brState'), range: $('brRange'),
    slider: $('slider'), segs: $('segs'), knob: $('knob'), down: $('brDown'), up: $('brUp'),
    age: $('age'), note: $('note'), retry: $('retry'),
    pages: Array.prototype.slice.call(document.querySelectorAll('.page')),
    dashTab: $('dashTab'), settingsTab: $('settingsTab'),
    dashPanel: $('dashPanel'), settingsPanel: $('settingsPanel'),
    dLink: $('dashLink'), dSrc: $('dashSrc'), dAge: $('dashAge'),
    banner: $('dashBanner'), bMsg: $('dashMsg'), bHint: $('dashHint'), dRetry: $('dashRetry'),
    dLive: $('dashLive'), gearX: $('gearX'), oilB: $('oilB'), coolB: $('coolB'), hud: $('hudBtn'),
    thrF: $('thrF'), brkF: $('brkF'), tticks: $('tticks'),
    tach: $('tachT'), rpmTrack: $('rpmTrack'), rpmFill: $('rpmFill'), rpmTicks: $('rpmTicks'),
    tabs: { dash: $('dashTab'), tach: $('tachTab'), game: $('gameTab'), readings: $('readingsTab'), settings: $('settingsTab') },
    panels: { dash: $('dashPanel'), tach: $('tachPanel'), game: $('gamePanel'), readings: $('readingsPanel'), settings: $('settingsPanel') },
    rMsg: $('readMsg'), rOmit: $('readOmitted'), rAge: $('readAge'), rGroups: $('readGroups'),
    gBox: $('gameBox'), gCv: $('gameCv'), gNote: $('gameNote'),
    rLive: $('readLive'), rawBox: $('rawBox'), rawCount: $('rawCount'), rawBody: $('rawBody'), rawEmpty: $('rawEmpty'),
  };
  const tl = {};
  ['rpm', 'spd', 'fuel', 'gear', 'oil', 'cool', 'thr', 'brk', 'clu'].forEach((p) => {
    tl[p] = { tile: $(p + 'T'), v: $(p + 'V'), s: $(p + 'S') };
  });

  const segs = [];
  for (let i = 1; i <= 16; i++) {
    const s = document.createElement('span');
    s.className = 'seg';
    s.style.setProperty('--h', (34 + (i - 1) * 66 / 15).toFixed(1) + '%');
    el.segs.appendChild(s);
    segs.push(s);
  }

  el.tach.style.setProperty('--yel-at', (RPM_YEL / RPM_MAX * 100) + '%');
  el.tach.style.setProperty('--red-at', (RPM_RED / RPM_MAX * 100) + '%');
  // Gray ticks every 500 RPM (taller at each 1000) and labels 0-8 at the same positions.
  for (let r = 0; r <= RPM_MAX; r += 500) {
    const at = (r / RPM_MAX * 100).toFixed(3) + '%';
    const i = document.createElement('i');
    if (r % 1000 === 0) i.className = 'mj';
    i.style.left = at;
    el.rpmTicks.appendChild(i);
    if (r % 1000 === 0) {
      const t = document.createElement('span');
      t.textContent = String(r / 1000);
      t.style.left = at;
      el.tticks.appendChild(t);
    }
  }

  // ---------- Readings catalog (from /can-replay.js) ----------
  // Only groups with a 3-digit hex standard ID and a decoder are used.
  const CAT = (() => {
    if (typeof CanReplay === 'undefined' || !CanReplay || !CanReplay.groups || !CanReplay.fields) return null;
    const G = CanReplay.groups, F = CanReplay.fields;
    const ids = Object.keys(G).filter((id) => /^[0-9a-f]{3}$/.test(id) && parseInt(id, 16) <= 0x7FF &&
      G[id] && typeof G[id].decode === 'function' && Array.isArray(G[id].keys));
    const keys = [];
    ids.forEach((id) => G[id].keys.forEach((k) => { if (F[k] && F[k].id === id) keys.push(k); }));
    return { ids: ids, keys: keys, groups: G, fields: F };
  })();
  const rowEl = {};
  (() => {
    if (!CAT) {
      const p = document.createElement('p');
      p.className = 'rempty';
      p.textContent = 'The signal catalog (can-replay.js) did not load. Raw frames are still listed below.';
      el.rGroups.appendChild(p);
      return;
    }
    const secOf = {};
    SECTIONS.forEach((s) => s[2].forEach((id) => { secOf[id] = s[0]; }));
    const lists = {};
    SECTIONS.forEach((s) => { lists[s[0]] = []; });
    CAT.keys.forEach((k) => lists[KEY_SECTION[k] || secOf[CAT.fields[k].id] || 'other'].push(k));
    SECTIONS.forEach((s) => {
      if (!lists[s[0]].length) return;
      const sec = document.createElement('section');
      sec.className = 'card sec';
      sec.setAttribute('aria-labelledby', 'rg-' + s[0]);
      const h = document.createElement('h2');
      h.className = 'label';
      h.id = 'rg-' + s[0];
      h.textContent = s[1];
      const dl = document.createElement('dl');
      dl.className = 'rlist';
      lists[s[0]].forEach((k) => {
        const f = CAT.fields[k];
        const row = document.createElement('div');
        row.className = 'rrow';
        row.dataset.st = 'none';
        const dt = document.createElement('dt');
        dt.className = 'rl';
        dt.textContent = f.label;
        const dd = document.createElement('dd');
        dd.className = 'rv';
        const x = document.createElement('span');
        x.className = 'rx';
        x.dataset.key = k;
        x.textContent = '--';
        dd.appendChild(x);
        if (f.unit && f.unit !== 'h:m:s' && f.kind !== 'bit') {
          const u = document.createElement('span');
          u.className = 'ru';
          u.textContent = f.unit;
          dd.appendChild(u);
        }
        const m = document.createElement('dd');
        m.className = 'rm';
        m.textContent = '0x' + f.id.toUpperCase();
        row.append(dt, dd, m);
        dl.appendChild(row);
        rowEl[k] = { row: row, x: x, m: m };
      });
      sec.append(h, dl);
      el.rGroups.appendChild(sec);
    });
  })();

  // conf: last state confirmed by the display. want*: user intent not yet confirmed.
  // ui: brightness under the user's finger. epoch: bumps on every control send and
  // completion, so a poll that started before a change can never overwrite it.
  // tel: last telemetry, kept only while fresh on the phone side (see liveTelem).
  const st = {
    conf: null, confAt: 0,
    conn: 'connecting', fails: 0,
    wantPage: null, wantBright: null, ui: null, dragging: false,
    inflight: null, epoch: 0, lastSendAt: 0, pumpTimer: 0,
    pollReq: null, pollTimer: 0, pollToken: 0,
    tab: 'dash', tel: null, telAt: 0, telPresent: null,
    rd: null, rdErr: '', rdSeq: 0, rawSeq: -1,
    gm: null, gmErr: '',
  };
  let noteTimer = 0;
  let frame = 0;
  let drag = null;

  function parseTelem(j) {
    if (!has(j, 'telemetry')) return { present: false, v: null };
    const t = j.telemetry;
    const out = { rpm: null, speedKmh: null, gear: null, throttlePct: null, brakeKpa: null, clutch: null, oilC: null, coolantC: null, fuelLitres: null };
    if (!t || typeof t !== 'object' || Array.isArray(t)) return { present: true, v: out };
    TELEM_NUM.forEach((k) => {
      const x = t[k];
      if (typeof x === 'number' && Number.isFinite(x)) out[k] = x;
    });
    // Optional estimate: outside 0..50 L breaks the contract, so it shows as no data.
    const f = t.fuelLitres;
    if (typeof f === 'number' && Number.isFinite(f) && f >= 0 && f <= FUEL_MAX_L) out.fuelLitres = f === 0 ? 0 : f;
    if (typeof t.gear === 'string') {
      const g = t.gear.trim().toUpperCase();
      if (/^[A-Z0-9]{1,2}$/.test(g)) out.gear = g;
    }
    if (typeof t.clutch === 'boolean') out.clutch = t.clutch;
    return { present: true, v: out };
  }

  function parseState(text, maxLen) {
    if (typeof text !== 'string' || text.length > (maxLen || MAX_REPLY)) return null;
    let j;
    try { j = JSON.parse(text); } catch (_) { return null; }
    if (!j || typeof j !== 'object' || Array.isArray(j)) return null;
    const b = (typeof j.brightness === 'string' && /^\d{1,2}$/.test(j.brightness)) ? Number(j.brightness) : j.brightness;
    if (typeof j.page !== 'string' || !has(PAGES, j.page)) return null;
    if (!Number.isInteger(b) || b < 1 || b > 16) return null;
    if (typeof j.source !== 'string' || !has(SOURCES, j.source)) return null;
    if (typeof j.link !== 'string' || !has(LINKS, j.link)) return null;
    return { page: j.page, brightness: b, source: j.source, link: j.link, telem: parseTelem(j), json: j };
  }

  // frames: [[id, flags, dlc, sourceAgeMs, "HEX"], ...]. Rows past MAX_ROWS are not
  // parsed and count as omitted; malformed rows are skipped and counted.
  function parseFrames(j) {
    if (!Array.isArray(j.frames) || !Number.isSafeInteger(j.omitted) || j.omitted < 0) return null;
    const n = Math.min(j.frames.length, MAX_ROWS);
    const rows = [];
    let bad = 0;
    for (let i = 0; i < n; i++) {
      const f = j.frames[i];
      if (!Array.isArray(f) || f.length !== 5) { bad++; continue; }
      const id = f[0], flags = f[1], dlc = f[2], age = f[3], hex = f[4];
      if (!Number.isInteger(flags) || flags < 0 || flags > 3 ||
          !Number.isInteger(id) || id < 0 || id > ((flags & 1) ? 0x1FFFFFFF : 0x7FF) ||
          !Number.isInteger(dlc) || dlc < 0 || dlc > 8 ||
          typeof age !== 'number' || !Number.isFinite(age) || age < 0 ||
          typeof hex !== 'string' || hex.length !== ((flags & 2) ? 0 : 2 * dlc) || !/^[0-9A-F]*$/.test(hex)) { bad++; continue; }
      rows.push({ id: id, flags: flags, dlc: dlc, age: age, hex: hex });
    }
    rows.sort((a, b) => (a.flags & 1) - (b.flags & 1) || a.id - b.id || a.flags - b.flags);
    return { rows: rows, omitted: j.omitted, bad: bad + j.frames.length - n };
  }

  function decodeGroup(id, hex, wheels) {
    const g = CAT.groups[id];
    const b = new Uint8Array(8);
    for (let i = 0; i < 8; i++) b[i] = parseInt(hex.substr(2 * i, 2), 16);
    let out;
    try { out = g.decode(b, wheels); } catch (_) { return null; }
    if (!Array.isArray(out) || out.length !== g.keys.length) return null;
    return out.map((v) => (typeof v === 'number' && Number.isFinite(v) ? v : null));
  }

  // started: request start time. Ages are measured from it, so a slow reply only ever
  // makes values look older, never fresher.
  function takeReadings(j, started) {
    const p = parseFrames(j);
    if (!p) { readFail('The display sent readings in an unexpected format.'); return; }
    const wheels = Array.isArray(j.wheels) && j.wheels.length === 4 &&
      j.wheels.every((v) => Number.isFinite(v) && v >= 0) ? j.wheels : null;
    const dec = {};
    if (CAT) CAT.ids.forEach((id) => {
      const num = parseInt(id, 16);
      let best = null, seen = false;
      p.rows.forEach((f) => {
        if (f.id !== num || (f.flags & 1)) return;
        seen = true;
        if (f.flags === 0 && f.dlc === 8 && (!best || f.age < best.age)) best = f;
      });
      if (!best) { dec[id] = seen ? { ok: false } : null; return; }
      const vals = decodeGroup(id, best.hex, id === '13c' ? wheels : null);
      dec[id] = vals ? { ok: true, age: best.age, vals: vals } : { ok: false };
    });
    st.rd = { t0: started, at: Date.now(), rows: p.rows, omitted: p.omitted, bad: p.bad, dec: dec, seq: ++st.rdSeq };
    st.rdErr = '';
  }
  function readFail(msg) { st.rd = null; st.rdErr = msg; }

  // ---------- Alcy1 game state (from /api/game) ----------
  function parseGame(j) {
    const g = j.game;
    const int = Number.isInteger;
    const num = (x) => x === null || (typeof x === 'number' && Number.isFinite(x));
    if (!g || typeof g !== 'object' || Array.isArray(g)) return null;
    if (!has(GAME_PHASE, g.phase) || !has(GAME_TAG, g.tag) || typeof g.dim !== 'boolean' ||
      typeof g.gear !== 'string' || !/^[1-6RN-]$/.test(g.gear)) return null;
    if (![g.ref, g.can, g.clutch, g.score, g.combo, g.best, g.shifts, g.syncSum, g.total].every(int)) return null;
    if (![g.rpm, g.speed, g.pedal, g.kpa, g.oil, g.cool].every(num)) return null;
    if (!Array.isArray(g.hist) || g.hist.length > 8 || g.hist.length > g.total ||
      !g.hist.every((h) => Array.isArray(h) && h.length === 4 && h.every(int) && h[2] >= 0 && h[2] < 6)) return null;
    const o = g.overlay;
    if (o !== null && (!o || typeof o !== 'object' || Array.isArray(o) ||
      ![o.age, o.left, o.rank, o.from, o.to, o.sync, o.gap, o.lock, o.points, o.mult].every(int) ||
      !(o.sealAge === null || int(o.sealAge)) || o.rank < 0 || o.rank > 5 ||
      typeof o.reason !== 'string' || typeof o.sealed !== 'boolean')) return null;
    return g;
  }
  // Same view the Alcy1 page builds, from the display's view fields.
  function gameView(link, g) {
    const v = {
      link: GAME_LINK[link] || 'WAIT', phase: GAME_PHASE[g.phase], rpm: g.rpm, kmh: g.speed, ped: g.pedal, kpa: g.kpa,
      clu: g.clutch < 0 ? null : g.clutch, can: g.can, ref: g.ref, oil: g.oil, cool: g.cool,
      gear: g.gear === '-' ? '–' : g.gear, gearDim: g.dim, rev: g.gear === 'R',
      gearTag: g.tag === 'disagree' ? 'CAN ' + (g.can || '–') : GAME_TAG[g.tag],
    };
    v.down = v.up = null;
    if (v.ref && v.kmh !== null && v.kmh >= 5 && !v.rev) {
      if (v.ref > 1) v.down = { g: v.ref - 1, rpm: Alcy1.targetRpm(v.kmh, v.ref - 1) };
      if (v.ref < 6) v.up = { g: v.ref + 1, rpm: Alcy1.targetRpm(v.kmh, v.ref + 1) };
    }
    v.money = !!(v.down && v.down.rpm > Alcy1.ceil);
    return v;
  }
  function takeGame(s) {
    const g = parseGame(s.json);
    if (!g) { st.gm = null; st.gmErr = 'The display sent game data in an unexpected format.'; return; }
    const now = performance.now(), prev = st.gm;
    let ui = null;
    const o = g.overlay;
    if (o && o.left > 0) {
      const rank = GAME_RANK[o.rank];
      ui = { kind: rank === 'X' ? 'nocall' : 'verdict', at: now - o.age, until: now + o.left,
        sealedAt: o.sealAge === null ? null : now - o.sealAge,
        rec: { rank: rank, reason: o.reason, from: o.from, fromLabel: o.from ? String(o.from) : 'N', to: o.to,
          sync: o.sync, gap: o.gap, tgtLock: o.lock, pts: o.points, mult: o.mult, sealed: o.sealed } };
      // Wi-Fi delay differs per reply. Keep the earliest start of the same result so its animation never steps back.
      const pu = prev && prev.ui;
      if (pu && pu.rec.rank === rank && pu.rec.from === o.from && pu.rec.to === o.to && Math.abs(pu.at - ui.at) < 300) {
        ui.at = Math.min(pu.at, ui.at);
        if (pu.sealedAt !== null && ui.sealedAt !== null) ui.sealedAt = Math.min(pu.sealedAt, ui.sealedAt);
      }
    }
    const hist = new Array(GAME_LIMITS.history);
    g.hist.forEach((h, k) => {
      hist[(g.total - g.hist.length + k) % GAME_LIMITS.history] = { from: h[0] ? String(h[0]) : 'N', to: h[1], rank: GAME_RANK[h[2]], sync: h[3] };
    });
    // The score counts up on the phone as on the LCD; a new session starts from its own score.
    const shown = prev && prev.ses.shown <= g.score ? prev.ses.shown : g.score;
    st.gm = { at: Date.now(), view: gameView(s.link, g), ui: ui,
      ses: { score: g.score, shown: shown, combo: g.combo, best: g.best, shifts: g.shifts, syncSum: g.syncSum, hist: hist, histN: g.total } };
    st.gmErr = '';
  }
  function liveGame() {
    if (st.gm && (st.conn === 'offline' || document.hidden || Date.now() - st.gm.at > GAME_HOLD_MS)) st.gm = null;
    return st.gm;
  }
  function liveReadings() {
    if (st.rd && (st.conn === 'offline' || document.hidden || Date.now() - st.rd.at > READ_HOLD_MS)) st.rd = null;
    return st.rd;
  }

  function request(path, init, timeoutMs) {
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), timeoutMs);
    const opts = Object.assign({ cache: 'no-store', credentials: 'same-origin', redirect: 'error', signal: ctrl.signal }, init);
    const promise = fetch(path, opts)
      .then((r) => r.text().then((text) => ({ ok: r.ok, status: r.status, text: text })))
      .finally(() => clearTimeout(timer));
    return { promise: promise, abort: () => ctrl.abort() };
  }

  function say(text, kind) {
    el.note.textContent = text;
    el.note.className = 'msg' + (kind ? ' ' + kind : '');
    if (st.tab === 'dash') el.dLive.textContent = text;
    if (st.tab === 'readings') el.rLive.textContent = text;
    clearTimeout(noteTimer);
    noteTimer = setTimeout(() => { el.note.textContent = ''; el.dLive.textContent = ''; el.rLive.textContent = ''; }, NOTE_MS);
  }

  function enabled() { return st.conf !== null && st.conn !== 'offline'; }
  function onDash() { return st.tab === 'dash'; }
  function onReadings() { return st.tab === 'readings'; }
  function onGame() { return st.tab === 'game'; }
  function pollMs() { return onDash() ? DASH_POLL_MS : onReadings() ? READ_POLL_MS : onGame() ? GAME_POLL_MS : POLL_MS; }
  function pollTimeoutMs() {
    return onDash() ? DASH_TIMEOUT_MS : onReadings() ? READ_TIMEOUT_MS : onGame() ? GAME_TIMEOUT_MS : POLL_TIMEOUT_MS;
  }

  function takeTelem(s) {
    st.telPresent = s.telem.present;
    st.tel = s.telem.v;
    st.telAt = st.tel ? Date.now() : 0;
  }
  function clearTelem() { st.tel = null; st.telAt = 0; }
  function liveTelem() {
    if (st.tel && (st.conn === 'offline' || document.hidden || Date.now() - st.telAt > TELEM_HOLD_MS)) clearTelem();
    return st.tel;
  }

  function reachable() {
    const was = st.conn;
    st.conn = 'ok';
    st.fails = 0;
    if (was === 'offline') say('Reconnected to the display.', 'ok');
  }

  function unreachable() {
    st.fails++;
    if (st.fails >= 2 && st.conn !== 'offline') {
      st.conn = 'offline';
      clearTelem();
      st.rd = null;
      st.gm = null;
      dropIntents();
      say(st.conf ? 'Lost contact with the display. Retrying.' : 'Cannot reach the display. Retrying.', 'bad');
    }
  }

  function dropIntents() {
    st.wantPage = null;
    st.wantBright = null;
    drag = null;
    st.dragging = false;
    st.ui = st.conf ? st.conf.brightness : null;
    clearTimeout(st.pumpTimer);
  }

  function accept(s) {
    st.conf = s;
    st.confAt = Date.now();
    if (st.wantPage === s.page) st.wantPage = null;
    if (st.wantBright === s.brightness) st.wantBright = null;
    const brightInFlight = st.inflight && st.inflight.field === 'brightness';
    if (!st.dragging && st.wantBright === null && !brightInFlight) st.ui = s.brightness;
    el.app.removeAttribute('aria-busy');
  }

  function backoffMs() {
    if (st.fails <= 1 && (onDash() || onReadings() || onGame())) return pollMs();
    return Math.min(BACKOFF_MAX_MS, 1000 * Math.pow(2, Math.max(0, st.fails - 1)));
  }

  function schedulePoll(ms) {
    clearTimeout(st.pollTimer);
    st.pollTimer = 0;
    if (document.hidden) return;
    st.pollTimer = setTimeout(poll, ms);
  }

  function cancelPoll() {
    clearTimeout(st.pollTimer);
    st.pollTimer = 0;
    if (st.pollReq) {
      const r = st.pollReq;
      st.pollReq = null;
      st.pollToken++;
      r.abort();
    }
  }

  // Exactly one request is ever outstanding: a poll never starts while a poll or a
  // control is in flight, and a control cancels any pending poll first.
  function poll() {
    clearTimeout(st.pollTimer);
    st.pollTimer = 0;
    if (document.hidden || st.pollReq) return;
    if (st.inflight) { schedulePoll(pollMs()); return; }
    const token = ++st.pollToken;
    const epoch = st.epoch;
    const started = Date.now();
    // /api/readings only while Readings is foreground; a tab switch cancels this
    // request (token bump), so a reply from the other endpoint is never applied.
    const reading = onReadings();
    const gaming = onGame();
    const req = request(reading ? '/api/readings' : gaming ? '/api/game' : '/api/state', { method: 'GET' }, pollTimeoutMs());
    st.pollReq = req;
    req.promise.then((r) => {
      if (token !== st.pollToken) return;
      st.pollReq = null;
      if (reading && (!r.ok || r.text.length > READ_MAX_REPLY)) {
        // The display answered, so the phone link works; only the readings are unusable.
        reachable();
        readFail(r.ok ? 'The readings reply was too large.' : 'The display answered HTTP ' + r.status + ' for readings.');
        schedulePoll(POLL_MS);
        return;
      }
      if (gaming && !r.ok) {
        reachable();
        st.gm = null;
        st.gmErr = r.status === 404 ? 'This display has no Alcy1 game feed. Upload v0.4.9 or later.'
          : 'The display answered HTTP ' + r.status + ' for game data.';
        schedulePoll(POLL_MS);
        return;
      }
      const s = r.ok ? parseState(r.text, reading ? READ_MAX_REPLY : gaming ? GAME_MAX_REPLY : MAX_REPLY) : null;
      if (!s) throw new Error('bad state');
      reachable();
      takeTelem(s);
      if (epoch === st.epoch && !st.inflight) accept(s);
      if (reading) takeReadings(s.json, started);
      if (gaming) takeGame(s);
      schedulePoll(Math.max(MIN_GAP_MS, pollMs() - (Date.now() - started)));
    }).catch(() => {
      if (token !== st.pollToken) return;
      st.pollReq = null;
      unreachable();
      schedulePoll(backoffMs());
    }).then(render);
  }

  function pump() {
    clearTimeout(st.pumpTimer);
    st.pumpTimer = 0;
    if (st.inflight || document.hidden) return;
    const c = st.conf;
    if (c && st.wantPage === c.page) st.wantPage = null;
    if (c && st.wantBright === c.brightness) st.wantBright = null;
    if (st.wantPage !== null) { send('page', st.wantPage); return; }
    if (st.wantBright !== null) {
      const wait = st.lastSendAt + SEND_GAP_MS - Date.now();
      if (wait > 0) { st.pumpTimer = setTimeout(pump, wait); return; }
      send('brightness', st.wantBright);
    }
  }

  function refuse(job, message) {
    if (job.field === 'page' && st.wantPage === job.value) st.wantPage = null;
    if (job.field === 'brightness' && st.wantBright === job.value) {
      st.wantBright = null;
      if (!st.dragging && st.conf) st.ui = st.conf.brightness;
    }
    say(message, 'bad');
  }

  function send(field, value) {
    cancelPoll();
    st.epoch++;
    const job = { field: field, value: value };
    const req = request('/api/control', {
      method: 'POST',
      headers: { 'X-ZD8-Remote': '1', 'Content-Type': 'application/x-www-form-urlencoded' },
      body: field + '=' + encodeURIComponent(String(value)),
    }, CONTROL_TIMEOUT_MS);
    st.inflight = job;
    st.lastSendAt = Date.now();
    let nextPoll = pollMs();
    render();
    req.promise.then((r) => {
      if (st.inflight !== job) return;
      st.inflight = null;
      st.epoch++;
      reachable();
      if (!r.ok) { refuse(job, 'The display refused the change (HTTP ' + r.status + ').'); nextPoll = 0; return; }
      const s = parseState(r.text);
      if (!s) { refuse(job, 'The display sent an unexpected reply.'); nextPoll = 0; return; }
      if (s.telem.present) takeTelem(s);
      accept(s);
      if (field === 'page' && s.page !== value && st.wantPage === value) {
        st.wantPage = null;
        say('The display stayed on ' + PAGES[s.page] + '.', 'bad');
      }
      if (field === 'brightness' && s.brightness !== value && st.wantBright === value) {
        st.wantBright = null;
        if (!st.dragging) st.ui = s.brightness;
        say('The display kept brightness ' + s.brightness + '.', 'bad');
      }
    }).catch(() => {
      if (st.inflight !== job) return;
      st.inflight = null;
      st.epoch++;
      unreachable();
      refuse(job, 'Change not confirmed. Checking the display…');
      nextPoll = 0;
    }).then(() => {
      render();
      schedulePoll(nextPoll);
      pump();
    });
  }

  function setDesired(v) {
    if (!st.conf) return;
    v = Math.max(1, Math.min(16, Math.round(v)));
    st.ui = v;
    st.wantBright = v;
    pump();
    scheduleRender();
  }

  function valueAt(clientX) {
    const r = el.segs.getBoundingClientRect();
    if (r.width <= 0) return st.ui || 1;
    const f = (clientX - r.left) / r.width;
    return Math.max(1, Math.min(16, Math.floor(f * 16) + 1));
  }

  function finishDrag() {
    st.dragging = false;
    if (st.conf && st.ui !== null) st.wantBright = st.ui;
    pump();
    render();
  }

  el.slider.addEventListener('pointerdown', (e) => {
    if (!enabled() || drag) return;
    if (e.pointerType === 'mouse' && e.button !== 0) return;
    drag = { id: e.pointerId, x: e.clientX, y: e.clientY, active: e.pointerType === 'mouse' };
    try { el.slider.setPointerCapture(e.pointerId); } catch (_) { /* capture is optional */ }
    if (drag.active) { st.dragging = true; setDesired(valueAt(e.clientX)); }
  });
  el.slider.addEventListener('pointermove', (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    if (!drag.active) {
      const dx = Math.abs(e.clientX - drag.x);
      const dy = Math.abs(e.clientY - drag.y);
      if (dx < 6 || dx < dy) return;
      drag.active = true;
      st.dragging = true;
    }
    setDesired(valueAt(e.clientX));
  });
  el.slider.addEventListener('pointerup', (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    const tapped = !drag.active;
    drag = null;
    if (tapped && enabled()) setDesired(valueAt(e.clientX));
    finishDrag();
  });
  el.slider.addEventListener('pointercancel', (e) => {
    if (!drag || e.pointerId !== drag.id) return;
    const wasActive = drag.active;
    drag = null;
    if (wasActive) finishDrag();
  });

  el.range.addEventListener('input', () => { if (enabled()) setDesired(Number(el.range.value)); });

  function nudge(d) {
    if (!enabled()) return;
    const base = st.ui !== null ? st.ui : st.conf.brightness;
    setDesired(base + d);
    render();
  }
  el.down.addEventListener('click', () => nudge(-1));
  el.up.addEventListener('click', () => nudge(1));

  el.pages.forEach((b) => {
    b.addEventListener('click', () => {
      if (!enabled()) return;
      st.wantPage = b.dataset.page;
      pump();
      render();
    });
  });

  function retryNow() {
    st.fails = 0;
    cancelPoll();
    poll();
    render();
  }
  el.retry.addEventListener('click', retryNow);
  el.dRetry.addEventListener('click', retryNow);

  // ---------- Tabs ----------
  function selectTab(name, focus) {
    if (TABS.indexOf(name) < 0) name = 'dash';
    const changed = st.tab !== name;
    st.tab = name;
    el.app.dataset.tab = name;
    TABS.forEach((t) => {
      const on = t === name;
      el.tabs[t].setAttribute('aria-selected', on ? 'true' : 'false');
      el.tabs[t].tabIndex = on ? 0 : -1;
      el.panels[t].hidden = !on;
    });
    try { sessionStorage.setItem(TAB_KEY, name); } catch (_) { /* storage is optional */ }
    if (focus) el.tabs[name].focus();
    if (name === 'game') startGame();
    // The framed tach polls /api/state itself; it runs only while its tab is open.
    const frame = $('tachFrame'), want = name === 'tach' ? '/tach?phone=1' : 'about:blank';
    if (frame && frame.getAttribute('src') !== want) frame.setAttribute('src', want);
    if (changed) {
      window.scrollTo(0, 0);
      st.rdErr = '';
      st.gmErr = '';
      // Switch endpoint and cadence now. Cancelling bumps the poll token so a reply to
      // the previous endpoint is ignored; a control in flight keeps the single-request rule.
      cancelPoll();
      if (!st.inflight && !document.hidden) schedulePoll(0);
    }
    render();
  }
  TABS.forEach((name, i) => {
    const t = el.tabs[name];
    t.addEventListener('click', () => selectTab(name, false));
    t.addEventListener('keydown', (e) => {
      let j = -1;
      if (e.key === 'ArrowRight' || e.key === 'ArrowDown') j = (i + 1) % TABS.length;
      else if (e.key === 'ArrowLeft' || e.key === 'ArrowUp') j = (i + TABS.length - 1) % TABS.length;
      else if (e.key === 'Home') j = 0;
      else if (e.key === 'End') j = TABS.length - 1;
      if (j < 0) return;
      e.preventDefault();
      selectTab(TABS[j], true);
    });
  });
  el.rawBox.addEventListener('toggle', () => { st.rawSeq = -1; renderReadings(); });

  // ---------- Alcy1 canvas ----------
  const game = { ctx: null, frame: 0, fonts: false };
  try { game.ctx = el.gCv.getContext ? el.gCv.getContext('2d') : null; } catch (_) { game.ctx = null; }
  function sizeGame() {
    if (!game.ctx || st.tab !== 'game') return;
    const box = el.gBox.getBoundingClientRect();
    const k = Math.min(box.width / 320, box.height / 170);
    if (!(k > 0)) return;
    const w = Math.floor(320 * k), h = Math.floor(170 * k), dpr = Math.min(3, window.devicePixelRatio || 1);
    const bw = Math.round(w * dpr), bh = Math.round(h * dpr);
    el.gCv.style.width = w + 'px';
    el.gCv.style.height = h + 'px';
    if (el.gCv.width !== bw || el.gCv.height !== bh) { el.gCv.width = bw; el.gCv.height = bh; }
    game.ctx.setTransform(bw / 320, 0, 0, bh / 170, 0, 0);
    drawGame(false);
  }
  function startGame() {
    // Fetch the two Barlow faces only once someone opens this tab.
    if (!game.fonts && document.fonts && typeof document.fonts.load === 'function') {
      game.fonts = true;
      ['600', '700'].forEach((w) => { document.fonts.load(w + ' 16px Barlow').catch(() => {}); });
    }
    sizeGame();
  }
  function drawGame(step) {
    if (!game.ctx || st.tab !== 'game' || document.hidden) return;
    const m = liveGame();
    if (!m) return;                       // keep the last picture, dimmed by renderGame
    const now = performance.now();
    if (step) {
      game.frame++;
      const s = m.ses;
      if (s.shown < s.score) s.shown += Math.floor((s.score - s.shown + 3) / 4);
    }
    if (m.ui && now > m.ui.until) m.ui = null;
    Alcy1.draw(game.ctx, { view: m.view, ses: m.ses, L: GAME_LIMITS, ui: m.ui, now: now, frame: game.frame });
  }
  function renderGame() {
    if (st.tab !== 'game') return;
    const m = liveGame();
    el.gBox.classList.toggle('stale', !m);
    let text = '', bad = false;
    if (st.conn === 'offline') { text = 'No contact with the display. Retrying.'; bad = true; }
    else if (st.gmErr) { text = st.gmErr; bad = true; }
    else if (!m) text = st.conf ? 'Waiting for game data from the display…' : 'Contacting the display…';
    else if (typeof matchMedia === 'function' && matchMedia('(orientation: portrait)').matches) text = 'Turn the phone sideways for a larger screen.';
    setText(el.gNote, text);
    el.gNote.className = 'gnote' + (bad ? ' bad' : '');
  }
  setInterval(() => drawGame(true), GAME_FRAME_MS);
  if (typeof ResizeObserver === 'function') new ResizeObserver(sizeGame).observe(el.gBox);
  window.addEventListener('resize', sizeGame);

  // ---------- Rendering ----------
  function setChip(node, text, kind) {
    if (node.textContent !== text) node.textContent = text;
    const cls = 'chip' + (kind ? ' ' + kind : '');
    if (node.className !== cls) node.className = cls;
  }
  function setText(node, text) { if (node.textContent !== text) node.textContent = text; }
  function fmt(x) { const r = Math.round(x); return String(r === 0 ? 0 : r); }

  function show(t, text, sr) {
    const nd = text === null;
    t.tile.classList.toggle('nd', nd);
    setText(t.v, nd ? '--' : text);
    setText(t.s, nd ? 'No data' : sr);
  }
  function setBar(node, frac) {
    const w = frac === null ? '0%' : (Math.max(0, Math.min(1, frac)) * 100).toFixed(1) + '%';
    if (node.dataset.w !== w) { node.dataset.w = w; node.style.width = w; }
  }
  function band(x, b) {
    if (x < b[0]) return ['cold', 'Cold'];
    if (x < b[1]) return ['ok', 'OK'];
    if (x < b[2]) return ['warm', 'Warm'];
    return ['hot', 'Hot'];
  }
  function showTemp(t, bandNode, x, bands) {
    if (x === null) {
      show(t, null);
      t.tile.dataset.band = 'nd';
      setText(bandNode, 'No data');
      bandNode.className = 'bw';
      return;
    }
    const bw = band(x, bands);
    show(t, fmt(x), fmt(x) + ' degrees Celsius, ' + bw[1]);
    t.tile.dataset.band = bw[0];
    setText(bandNode, bw[1]);
    bandNode.className = 'bw ' + bw[0];
  }

  function ageText() {
    if (!st.conf) {
      return st.conn === 'offline'
        ? 'Join the Wi‑Fi network shown on the display, then tap Retry now.'
        : 'Contacting the display…';
    }
    const s = Math.max(0, Math.round((Date.now() - st.confAt) / 1000));
    if (st.conn === 'ok' && s < 4) return 'Showing the display’s current settings.';
    return 'Last confirmed ' + (s < 60 ? s + ' s' : Math.floor(s / 60) + ' min') + ' ago.';
  }

  function scheduleRender() {
    if (!frame) frame = requestAnimationFrame(() => { frame = 0; render(); });
  }

  function renderDash() {
    const T = liveTelem();
    const c = st.conf;
    const ok = st.conn === 'ok';
    const off = st.conn === 'offline';
    const val = (k) => (T ? T[k] : null);

    // Car data (display <-> car) is reported by the display; it is unknown while the
    // phone <-> display link is down.
    // Compact strip wording; Settings keeps the full LINKS/SOURCES text.
    if (c && !off) {
      setChip(el.dLink, DASH_LINK[c.link], ok ? LINKS[c.link][1] : '');
      setChip(el.dSrc, DASH_SRC[c.source], ok ? SOURCES[c.source][1] : '');
    } else {
      setChip(el.dLink, off ? 'Unknown' : '—', '');
      setChip(el.dSrc, '—', '');
    }

    // Only problems are shown here; a healthy feed needs no age readout.
    let age = '';
    if (!T && !off && c) age = st.telPresent === false ? 'No telemetry' : 'No data';
    setText(el.dAge, age);
    el.dAge.classList.toggle('warn', !!age);
    el.dAge.title = age === 'No telemetry' ? 'This display firmware sends no telemetry' : age;

    // Fill width is the exact clamped fraction of the raw value (not the rounded text),
    // so any change moves it proportionally. No data -> width 0, never a full bar.
    const rpm = val('rpm');
    show(tl.rpm, rpm === null ? null : fmt(rpm), rpm === null ? '' : fmt(rpm) + ' RPM');
    el.tach.classList.toggle('nd', rpm === null);
    const frac = rpm === null ? null : Math.max(0, Math.min(1, rpm / RPM_MAX));
    const fw = frac === null ? '0%' : (frac * 100).toFixed(4) + '%';
    if (el.rpmFill.dataset.w !== fw) {
      el.rpmFill.dataset.w = fw;
      el.rpmFill.style.width = fw;
    }
    el.rpmFill.dataset.frac = frac === null ? '' : frac.toFixed(6);
    el.rpmTrack.dataset.zone = rpm === null ? 'nd' : rpm >= RPM_RED ? 'red' : rpm >= RPM_YEL ? 'yel' : 'norm';

    const spd = val('speedKmh');
    show(tl.spd, spd === null ? null : fmt(spd), spd === null ? '' : fmt(spd) + ' kilometres per hour');

    const fuel = val('fuelLitres');
    show(tl.fuel, fuel === null ? null : fuel.toFixed(1), fuel === null ? '' : 'Estimated ' + fuel.toFixed(1) + ' litres');

    // Neutral and the gap between gears stay blank while car data is live, so the
    // tile does not flash N or -- during every shift. No car data at all still shows --.
    const g = val('gear');
    const gBlank = T !== null && (g === null || g === 'N');
    if (gBlank) {
      tl.gear.tile.classList.remove('nd');
      setText(tl.gear.v, '');
      setText(tl.gear.s, g === 'N' ? 'Neutral' : 'No gear');
    } else {
      show(tl.gear, g, g === 'R' ? 'Reverse' : 'Gear ' + g);
    }
    tl.gear.tile.classList.toggle('rev', g === 'R');
    setText(el.gearX, g === null && !gBlank ? 'No data' : '');

    showTemp(tl.oil, el.oilB, val('oilC'), OIL_BANDS);
    showTemp(tl.cool, el.coolB, val('coolantC'), COOL_BANDS);

    const thr = val('throttlePct');
    show(tl.thr, thr === null ? null : fmt(thr), thr === null ? '' : fmt(thr) + ' percent');
    setBar(el.thrF, thr === null ? null : thr / 100);

    const brk = val('brakeKpa');
    show(tl.brk, brk === null ? null : fmt(brk), brk === null ? '' : fmt(brk) + ' kilopascal');
    setBar(el.brkF, brk === null ? null : brk / BRAKE_FULL_KPA);

    const clu = val('clutch');
    show(tl.clu, clu === null ? null : (clu ? 'Down' : 'Up'), clu ? 'Pedal pressed' : 'Pedal released');
    tl.clu.tile.classList.toggle('down', clu === true);

    let msg = '';
    let hint = '';
    if (off) {
      msg = c ? 'Lost contact with the display' : 'Cannot reach the display';
      hint = 'This phone has no working Wi‑Fi link to the display. Join the network shown on the display, then tap Retry now.';
    } else if (!c) {
      msg = 'Contacting the display…';
    }
    el.banner.hidden = !msg;
    el.banner.classList.toggle('bad', off);
    setText(el.bMsg, msg);
    setText(el.bHint, hint);
    el.bHint.hidden = !hint;
    el.dRetry.hidden = !off;
  }

  function ageStr(ms) { return ms < 1000 ? Math.round(ms) + ' ms' : (ms / 1000).toFixed(1) + ' s'; }
  function pad2(n) { return (n < 10 ? '0' : '') + n; }
  function fmtReading(f, v) {
    if (f.kind === 'bit' && (v === 0 || v === 1)) return v ? 'On' : 'Off';
    if (f.unit === 'h:m:s') {
      const t = Math.round(v);
      return Math.floor(t / 3600) + ':' + pad2(Math.floor(t / 60) % 60) + ':' + pad2(t % 60);
    }
    if (f.kind === 'step' || f.unit === 'raw' || Number.isInteger(v)) return String(v === 0 ? 0 : v);
    const s = v.toFixed(has(DIGITS, f.unit) ? DIGITS[f.unit] : 2);
    return /^-0(\.0*)?$/.test(s) ? s.slice(1) : s;
  }
  const ST_TEXT = { none: '', missing: 'No frame', nodecode: 'Frame not decodable', stale: 'Stale', unavailable: 'Not available', fresh: '' };

  function renderReadings() {
    if (!onReadings()) return;
    const R = liveReadings();
    const now = Date.now();
    const off = st.conn === 'offline';

    let msg = '';
    if (off) msg = 'No phone link to the display. Readings cleared.';
    else if (st.rdErr) msg = st.rdErr;
    else if (!R) msg = 'Waiting for readings…';
    else if (!R.rows.length) msg = st.conf && st.conf.source === 'demo'
      ? 'Demo data has no raw CAN frames, so no signals can be decoded.' : 'No CAN frames received yet.';
    setText(el.rMsg, msg);
    el.rMsg.className = 'msg' + (off || st.rdErr ? ' bad' : '');

    const omitted = R ? R.omitted : 0;
    el.rOmit.hidden = !omitted;
    setText(el.rOmit, omitted ? omitted + ' frames skipped' : '');
    el.rOmit.title = omitted ? 'Arrivals for extra IDs since the 128-entry table filled' : '';
    setText(el.rAge, R ? R.rows.length + ' IDs' + (R.bad ? ' · ' + R.bad + ' malformed ignored' : '') +
      ' · updated ' + ageStr(now - R.at) + ' ago' : '');

    if (CAT) CAT.keys.forEach((k) => {
      const f = CAT.fields[k];
      const r = rowEl[k];
      const d = R ? R.dec[f.id] : undefined;
      let s, v = null, age = null;
      if (!R) s = 'none';
      else if (!d) s = 'missing';
      else if (!d.ok) s = 'nodecode';
      else {
        age = d.age + (now - R.t0);
        if (age > f.ttl) s = 'stale';
        else if (d.vals[f.col] === null) s = 'unavailable';
        else { s = 'fresh'; v = d.vals[f.col]; }
      }
      if (r.row.dataset.st !== s) r.row.dataset.st = s;
      setText(r.x, v === null ? '--' : fmtReading(f, v));
      const bc = f.kind === 'bit' && v !== null ? (v ? 'rx b1' : 'rx b0') : 'rx';
      if (r.x.className !== bc) r.x.className = bc;
      const parts = ['0x' + f.id.toUpperCase()];
      if (ST_TEXT[s]) parts.push(ST_TEXT[s]);
      if (age !== null) parts.push(ageStr(age));
      setText(r.m, parts.join(' · '));
    });

    setText(el.rawCount, R ? R.rows.length + ' IDs' : '—');
    setText(el.rawEmpty, !R ? 'No live readings.' : R.rows.length ? '' : 'No frames in this reply.');
    if (!el.rawBox.open) return;
    const seq = R ? R.seq : 0;
    if (st.rawSeq !== seq) {
      st.rawSeq = seq;
      const frag = document.createDocumentFragment();
      (R ? R.rows : []).forEach((f) => {
        const tr = document.createElement('tr');
        const ext = !!(f.flags & 1), rtr = !!(f.flags & 2);
        const key = f.id.toString(16).padStart(3, '0');
        const known = !!CAT && !ext && CAT.ids.indexOf(key) >= 0;
        if (!known) tr.className = 'unk';
        const cells = [
          '0x' + f.id.toString(16).toUpperCase().padStart(ext ? 8 : 3, '0'),
          (ext ? 'Ext' : 'Std') + (rtr ? ' · RTR' : ''),
          String(f.dlc),
          rtr ? 'RTR, no data' : f.dlc ? f.hex.match(/../g).join(' ') : '—',
          '',
          known ? (f.flags === 0 && f.dlc === 8 ? 'Decoded' : 'Not decodable') : 'Unknown ID',
        ];
        cells.forEach((c) => { const td = document.createElement('td'); td.textContent = c; tr.appendChild(td); });
        tr.cells[4].dataset.age = String(f.age);
        frag.appendChild(tr);
      });
      el.rawBody.replaceChildren(frag);
    }
    if (R) Array.prototype.forEach.call(el.rawBody.rows, (tr) => {
      setText(tr.cells[4], ageStr(Number(tr.cells[4].dataset.age) + (now - R.t0)));
    });
  }

  function renderSettings() {
    const c = st.conf;
    const ok = st.conn === 'ok';
    const on = enabled();
    const stale = !!c && !ok;
    el.app.classList.toggle('stale', stale);

    if (c) {
      const L = LINKS[c.link];
      const S = SOURCES[c.source];
      setChip(el.link, L[0], stale ? '' : L[1]);
      setChip(el.src, S[0], stale ? '' : S[1]);
    } else {
      setChip(el.link, '—', '');
      setChip(el.src, '—', '');
    }

    const flightPage = st.inflight && st.inflight.field === 'page' ? st.inflight.value : null;
    el.pages.forEach((b) => {
      const slug = b.dataset.page;
      const isOn = !!c && c.page === slug;
      const sending = flightPage === slug;
      const queued = !sending && st.wantPage === slug;
      b.classList.toggle('on', isOn);
      b.classList.toggle('pend', sending || queued);
      b.setAttribute('aria-pressed', isOn ? 'true' : 'false');
      b.disabled = !on;
      const text = sending ? 'Sending' : queued ? 'Queued' : isOn ? (ok ? 'On screen' : 'Last known') : '';
      const ps = b.querySelector('.ps');
      if (ps.textContent !== text) ps.textContent = text;
    });

    const conf = c ? c.brightness : null;
    const want = st.ui !== null ? st.ui : conf;
    const pend = conf !== null && want !== null && want !== conf;
    const flightB = st.inflight && st.inflight.field === 'brightness';
    el.num.textContent = conf === null ? '--' : String(conf);
    el.to.textContent = pend ? '→ ' + want : '';
    el.bstate.classList.toggle('pend', pend);
    el.bstate.textContent = conf === null ? 'Unknown'
      : pend ? (flightB ? 'Sending…' : st.dragging ? 'Adjusting' : 'Queued')
      : (ok ? 'On screen' : 'Last known');

    const lo = conf === null ? 0 : Math.min(conf, want);
    const hi = conf === null ? 0 : Math.max(conf, want);
    for (let i = 1; i <= 16; i++) {
      const lit = conf !== null && i <= lo;
      const p = pend && i > lo && i <= hi;
      const cls = 'seg' + (lit ? ' on' : '') + (p ? ' pend' : '');
      if (segs[i - 1].className !== cls) segs[i - 1].className = cls;
    }

    if (want !== null) {
      el.knob.style.display = 'block';
      el.knob.style.left = 'calc((100% - 45px) * ' + ((want - 0.5) / 16).toFixed(5) + ' + ' + ((want - 1) * 3) + 'px)';
      el.range.value = String(want);
      el.range.setAttribute('aria-valuetext', want + ' of 16' + (pend ? ', display still at ' + conf : ''));
    } else {
      el.knob.style.display = 'none';
      el.range.setAttribute('aria-valuetext', 'Unknown');
    }
    el.range.disabled = !on;
    el.slider.classList.toggle('off', !on);
    el.down.disabled = !on || want === null || want <= 1;
    el.up.disabled = !on || want === null || want >= 16;

    el.retry.hidden = st.conn !== 'offline';
    el.age.textContent = ageText();
  }

  function render() {
    const c = st.conf;
    if (st.conn === 'ok') setChip(el.conn, 'Connected', 'ok');
    else if (st.conn === 'offline') setChip(el.conn, 'Offline', 'bad');
    else setChip(el.conn, c ? 'Reconnecting' : 'Connecting', '');
    renderSettings();
    renderDash();
    renderReadings();
    renderGame();
  }

  function wake() {
    if (document.hidden) return;
    if (st.conf && st.conn === 'ok' && Date.now() - st.confAt > 4000) st.conn = 'connecting';
    if (st.fails > 1) st.fails = 1;
    if (!st.pollReq) poll();
    render();
  }

  document.addEventListener('visibilitychange', () => {
    if (document.hidden) { cancelPoll(); dropIntents(); clearTelem(); st.rd = null; st.gm = null; render(); }
    else wake();
  });
  window.addEventListener('pageshow', (e) => { if (e.persisted) wake(); });
  window.addEventListener('online', wake);
  window.addEventListener('focus', wake);
  // Local clock only: ages and the phone-side freshness cut-off. No network here.
  setInterval(() => {
    if (document.hidden) return;
    renderDash();
    renderReadings();
    renderGame();
    el.age.textContent = ageText();
  }, 250);

  // HUD mirror lives on this phone only; the display never sees it.
  function setHud(on, save) {
    el.app.classList.toggle('mirror', on);
    el.hud.setAttribute('aria-pressed', on ? 'true' : 'false');
    if (save) { try { localStorage.setItem(HUD_KEY, on ? '1' : '0'); } catch (_) { /* storage is optional */ } }
  }
  el.hud.addEventListener('click', () => setHud(!el.app.classList.contains('mirror'), true));
  let hud = false;
  try { hud = localStorage.getItem(HUD_KEY) === '1'; } catch (_) { /* default off */ }
  setHud(hud, false);

  let initial = 'dash';
  try { const t = sessionStorage.getItem(TAB_KEY); if (TABS.indexOf(t) >= 0) initial = t; } catch (_) { /* default */ }
  selectTab(initial, false);
  poll();
})();
</script>
</body>
</html>
)ZD8HTML";
