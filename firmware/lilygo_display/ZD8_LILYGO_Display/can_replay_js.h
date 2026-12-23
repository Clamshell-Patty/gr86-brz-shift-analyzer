#pragma once
static const char kCanReplayJs[] = R"ZD8CAN(/* Offline reader for Waveshare ZD8REC and its Z8C1 packets.
   Wire validation follows tools/capture_usb.py. Signal masks and validity follow gen2_decoder.h. */
'use strict';
const CanReplay = (() => {
  const G = 9.80665;
  const groups = {}, fields = {};
  function group(id, ttl, definitions, decode) {
    const keys = [];
    for (const [key, label, unit = '', kind = 'line'] of definitions) {
      fields[key] = {key, label, unit, kind, id, col:keys.length, ttl};
      keys.push(key);
    }
    groups[id] = {keys, decode};
  }
  const bit = (v, mask) => Number(Boolean(v & mask));
  const u16 = (b,i) => b[i] | (b[i+1]<<8);
  const s16 = (b,i) => (u16(b,i)<<16)>>16;
  const s8 = v => (v<<24)>>24;
  const round = (v, digits=3) => +v.toFixed(digits);
  group('040',200,[['rpm','Engine speed','rpm'],['pedal','Accelerator','%'],['neutral','Neutral','','bit']], b =>
    [u16(b,2)&16383,round(b[4]/2.55,2),bit(b[3],128)]);
  group('041',500,[['acClutch','A/C compressor clutch','','bit']], b=>[bit(b[7],2)]);
  group('138',200,[['steer','Steering wheel','°'],['yaw','Yaw rate','°/s']], b=>[round(-.1*s16(b,2)),round(-.2725*s16(b,4),4)]);
  group('139',200,[['speed','Vehicle speed','km/h'],['brake','Brake pressure estimate','bar'],['brakeOn','Brake switch','','bit']], b=>
    [round((u16(b,2)&8191)*.015694*3.6,4),round(b[5]*1.28,2),bit(b[4],4)]);
  group('13b',200,[['ax','Longitudinal acceleration','g'],['ay','Lateral acceleration · left +','g']], b=>[round(-s8(b[7])*.1/G,5),round(s8(b[6])*.2/G,5)]);
  group('143',200,[['speed2','Alternate vehicle speed','km/h']],b=>[round((u16(b,3)&16383)*.015694*3.6,4)]);
  group('228',500,[['rev','Reverse','','bit']], b=>[bit(b[2],1)]);
  group('241',500,[['gear','Reported forward gear','','step'],['clutch','Clutch switch','','bit']], b=>{
    const g=(b[4]>>3)&7; return [g>=1&&g<=6?g:null,bit(b[5],128)];
  });
  group('345',2000,[['oil','Oil temperature','°C'],['water','Coolant','°C']],b=>[b[3]-40,b[4]-40]);
  group('390',500,[['air','Ambient temperature','°C'],['left','Left indicator lamp','','bit'],['right','Right indicator lamp','','bit']],b=>[b[4]/2-40,bit(b[6],4),bit(b[6],8)]);
  fields.air.ttl=2000;
  group('393',2000,[['fuel','Fuel estimate','%'],['fuelRaw','Fuel sensor code','raw']],b=>{const r=u16(b,4)&1023;return [r<1022?round(100-r/10.23,2):null,r];});
  group('3ae',500,[['indicator','Indicator mode code','raw','step']],b=>{const v=(b[3]>>4)&7;return [[0,1,3,5].includes(v)?v:null];});
  group('3ac',500,[['doorL','Driver door','','bit'],['doorR','Passenger door','','bit'],['park','Parking brake','','bit'],
    ['high','High beams','','bit'],['rev2','Reverse duplicate','','bit'],['brake2','Brake duplicate','','bit']],b=>
    [bit(b[4],1),bit(b[4],2),bit(b[6],32),bit(b[7],4),bit(b[6],16),bit(b[6],64)]);
  group('652',3000,[['unlock','Unlock bits','raw','step'],['doorL2','Driver door duplicate','','bit'],['doorR2','Passenger door duplicate','','bit']],b=>[b[2]&3,bit(b[3],1),bit(b[3],2)]);
  group('651',3000,[['high2','High beams duplicate','','bit']],b=>[bit(b[3],1)]);
  group('2d2',500,[['fan','Cooling fan candidate','','bit'],['acReq','A/C request candidate','','bit']],b=>[bit(b[4],32),bit(b[2],8)]);
  group('6b1',2500,[['clock','Vehicle clock','h:m:s','step']],b=>{
    const h=(b[2]>>1)&31,m=b[3],s=b[4];return [h<24&&m<60&&s<60?h*3600+m*60+s:null];
  });
  group('6e2',3000,['FL','FR','RL','RR'].map(w=>['tp'+w,'TPMS '+w+' code','raw','step']),b=>[3,4,5,6].map(i=>(b[i]>>1)>=126?null:b[i]));
// Additional observations on the two recorded ASC drives. The labels preserve
// the limits of the evidence in docs/can-signals.md. Runs in the phone catalog.
function appendFields(id, ttl, definitions, read) {
  const prior = groups[id];
  group(id, ttl, definitions, read);
  if (!prior) return;
  const extra = groups[id].keys;
  for (const key of extra) fields[key].col += prior.keys.length;
  groups[id] = {keys: prior.keys.concat(extra), decode: (bytes, wheels) =>
    prior.decode(bytes).concat(read(bytes, wheels))};
}

appendFields('13c', 200, [
  ['wheelFL', 'Front left wheel estimate', 'km/h'], ['wheelFR', 'Front right wheel estimate', 'km/h'],
  ['wheelRL', 'Rear left wheel estimate', 'km/h'], ['wheelRR', 'Rear right wheel estimate', 'km/h'],
  ['wheelModeBit', 'Mode companion · 13C B6.6', '', 'bit']
], (b, wheels) => [...(wheels || [null, null, null, null]), bit(b[6], 64)]);
appendFields('328', 500, [
  ['trackEvent', 'TRACK-associated event', '', 'bit'], ['tcEvent', 'TC-off-associated event', '', 'bit']
], b => [bit(b[3], 64) & bit(b[4], 1), bit(b[4], 1) & bit(b[5], 128)]);
appendFields('321', 500, [
  ['modeBit4', 'Mode companion · 321 B1.4', '', 'bit'], ['modeBit5', 'Mode companion · 321 B1.5', '', 'bit']
], b => [bit(b[1], 16), bit(b[1], 32)]);
appendFields('3a2', 500, [['distanceCount', 'Distance counter', 'raw', 'step']], b => [b[2]]);
appendFields('68d', 3000, [['distanceCopy', 'Distance counter copy', 'raw', 'step']], b => [b[2]]);
appendFields('660', 1500, [['timeCount', 'Elapsed time counter', 'raw', 'step']], b => [(b[6] << 8) | b[7]]);
appendFields('138', 200, [
  ['brakeA', 'Brake estimate · channel A', 'bar'], ['brakeB', 'Brake estimate · channel B', 'bar'],
  ['hardBrake', 'Hard-braking event candidate', '', 'bit']
], b => [round(b[6] * 0.8), round(b[7] * 0.8), bit(b[1], 128)]);
appendFields('13b', 200, [
  ['cornerEvent', 'Corner or braking event candidate', '', 'bit'], ['cornerWord', 'Event companion word', 'raw']
], b => [bit(b[1], 64), u16(b, 2)]);
appendFields('040', 200, [
  ['pedalB5', 'Accelerator companion · B5', '%'], ['pedalB6', 'Accelerator companion · B6', '%']
], b => [round(b[5] / 2.55, 2), round(b[6] / 2.55, 2)]);
appendFields('3ac', 500, [
  ['dashLight', 'Dash lighting candidate', '', 'bit'], ['lowBeam', 'Low beams candidate', '', 'bit']
], b => [bit(b[7], 1), bit(b[7], 2)]);
appendFields('390', 500, [['beltWarn', 'Driver belt warning candidate', '', 'bit']], b => [bit(b[6], 1)]);
// Snow-day correlated & observed candidates (2026-12-19, docs/can-signals.md).
appendFields('139', 200, [
  ['absActive', 'ABS active intervention', '', 'bit'],
  ['tcActive', 'TC / VSC active intervention', '', 'bit']
], b => [bit(b[4], 16), bit(b[4], 32)]);
appendFields('13b', 200, [
  ['absMirror', 'ABS active mirror · 13B B1.7', '', 'bit'],
  ['tcMirror', 'TC / VSC active mirror · 13B B1.5', '', 'bit'],
  ['vscTorqueCap', 'VSC-to-ECM torque cap (65535 idle)', 'raw']
], b => [bit(b[1], 128), bit(b[1], 32), u16(b, 4)]);
appendFields('328', 500, [
  ['slipLamp', 'Cluster slip lamp · 328 B4.1', '', 'bit'],
  ['tcOffAny', 'TC/VSC mode disabled · 328 B4.0', '', 'bit'],
  ['tcOffFull', 'TC/VSC full OFF · 328 B5.7', '', 'bit']
], b => [bit(b[4], 2), bit(b[4], 1), bit(b[5], 128)]);
appendFields('118', 200, [
  ['epsAssist', 'EPS power steering assist candidate', 'raw'],
  ['epsTempC', 'EPS unit temp candidate', '°C']
], b => [u16(b, 3), b[5] - 40]);
appendFields('321', 500, [
  ['eyesightLead', 'EyeSight lead distance (1..14, 15 clear)', 'band']
], b => [b[7]]);
appendFields('322', 500, [
  ['eyesightBrake', 'EyeSight early closing (B1.7)', '', 'bit'],
  ['eyesightAlert', 'EyeSight alert (0x02 BRAKE / 0x0B LDW R / 0x0C LDW L / 0x0E LVSA)', 'raw']
], b => [bit(b[1], 128), b[4]]);
appendFields('228', 500, [
  ['bsmLeft', 'Blind-spot radar left', '', 'bit'],
  ['bsmRight', 'Blind-spot radar right', '', 'bit'],
  ['bsmFastL', 'Blind-spot fast approach left', '', 'bit'],
  ['bsmFastR', 'Blind-spot fast approach right', '', 'bit'],
  ['rctaLeft', 'RCTA rear cross-traffic left', '', 'bit'],
  ['rctaRight', 'RCTA rear cross-traffic right', '', 'bit']
], b => [bit(b[6], 2), bit(b[6], 1), bit(b[7], 8), bit(b[7], 4), bit(b[7], 128), bit(b[7], 64)]);
appendFields('041', 200, [
  ['fuelCut', 'Injector fuel cut (DFCO / limiter)', '', 'bit'],
  ['idleClosedLoop', 'Closed-loop idle candidate', '', 'bit'],
  ['driverTorque', 'Driver torque demand candidate', 'raw'],
  ['deliveredTorque', 'ECM delivered torque candidate', 'raw']
], b => [bit(b[7], 4), bit(b[3], 128), u16(b, 2), u16(b, 4)]);
appendFields('241', 200, [
  ['fuelFlowLh', 'Fuel injection flow rate', 'L/h']
], b => [round(u16(b, 2) * 0.0036, 2)]);
appendFields('39a', 1000, [
  ['instFuelEcon', 'Instant fuel economy candidate', 'L/100km']
], b => [round((b[4] | ((b[5] & 15) << 8)) * 0.1, 1)]);
appendFields('3a2', 500, [
  ['odometerKm', 'Vehicle odometer (24-bit)', 'km']
], b => [round((b[2] | (b[3] << 8) | (b[4] << 16)) * 0.1, 1)]);
appendFields('68d', 3000, [
  ['odometerCopyKm', 'Vehicle odometer copy (24-bit)', 'km']
], b => [round((b[2] | (b[3] << 8) | (b[4] << 16)) * 0.1, 1)]);
appendFields('68c', 3000, [
  ['rangeDteKm', 'Range DTE candidate', 'km']
], b => [b[2] * 10]);
appendFields('345', 1000, [
  ['baroKpaEst', 'Barometric pressure est', 'kPa'],
  ['altRaw', 'Smart alternator raw candidate', 'raw']
], b => [round(b[6] * 0.5, 1), b[7]]);
appendFields('146', 200, [
  ['rpmMirror50Hz', '50 Hz RPM mirror candidate', 'rpm'],
  ['throttlePlate', 'Throttle plate candidate', 'raw']
], b => [u16(b, 2) & 0x3fff, b[4]]);
appendFields('32b', 500, [
  ['movingFlag', 'Vehicle moving flag candidate', '', 'bit']
], b => [bit(b[6], 1)]);

  return {fields, groups};
})();
)ZD8CAN";
