#pragma once
// BLOCK digit strokes from the dashboard design board, 2026-11-18. Original design geometry.
namespace zd8 { namespace instruments {
struct Stroke {int8_t x,y,xx,yy;};
constexpr Stroke glyph_0[]={{22,8,38,8},{38,8,52,22},{52,22,52,78},{52,78,38,92},{38,92,22,92},{22,92,8,78},{8,78,8,22},{8,22,22,8}};
constexpr Stroke glyph_1[]={{14,28,36,8},{36,8,36,92},{18,92,54,92}};
constexpr Stroke glyph_2[]={{8,32,8,22},{8,22,22,8},{22,8,38,8},{38,8,52,22},{52,22,52,40},{52,40,8,86},{8,86,8,92},{8,92,60,92}};
constexpr Stroke glyph_3[]={{0,8,38,8},{38,8,52,22},{52,22,52,36},{52,36,38,50},{38,50,20,50},{38,50,52,64},{52,64,52,78},{52,78,38,92},{38,92,0,92}};
constexpr Stroke glyph_4[]={{42,100,42,6},{42,6,8,66},{8,66,60,66}};
constexpr Stroke glyph_5[]={{60,8,8,8},{8,8,8,48},{8,48,38,48},{38,48,52,62},{52,62,52,78},{52,78,38,92},{38,92,0,92}};
constexpr Stroke glyph_6[]={{56,8,22,8},{22,8,8,22},{8,22,8,78},{8,78,22,92},{22,92,38,92},{38,92,52,78},{52,78,52,62},{52,62,38,48},{38,48,8,48}};
constexpr Stroke glyph_7[]={{0,8,52,8},{52,8,52,24},{52,24,26,100}};
constexpr Stroke glyph_8[]={{22,8,38,8},{38,8,52,22},{52,22,52,36},{52,36,38,50},{38,50,22,50},{22,50,8,36},{8,36,8,22},{8,22,22,8},{22,50,38,50},{38,50,52,64},{52,64,52,78},{52,78,38,92},{38,92,22,92},{22,92,8,78},{8,78,8,64},{8,64,22,50}};
constexpr Stroke glyph_9[]={{4,92,38,92},{38,92,52,78},{52,78,52,22},{52,22,38,8},{38,8,22,8},{22,8,8,22},{8,22,8,38},{8,38,22,52},{22,52,52,52}};
constexpr Stroke glyph_N[]={{8,100,8,8},{8,8,52,92},{52,92,52,0}};
constexpr Stroke glyph_R[]={{8,100,8,8},{8,8,38,8},{38,8,52,22},{52,22,52,40},{52,40,38,54},{38,54,8,54},{28,54,54,100}};
constexpr Stroke glyph_dash[]={{10,50,50,50}};
constexpr Stroke glyph_point[]={{9,92,25,92}};
inline const Stroke *glyph(char ch,unsigned &n){switch(ch){
case '0':n=sizeof(glyph_0)/sizeof(Stroke);return glyph_0;
case '1':n=sizeof(glyph_1)/sizeof(Stroke);return glyph_1;
case '2':n=sizeof(glyph_2)/sizeof(Stroke);return glyph_2;
case '3':n=sizeof(glyph_3)/sizeof(Stroke);return glyph_3;
case '4':n=sizeof(glyph_4)/sizeof(Stroke);return glyph_4;
case '5':n=sizeof(glyph_5)/sizeof(Stroke);return glyph_5;
case '6':n=sizeof(glyph_6)/sizeof(Stroke);return glyph_6;
case '7':n=sizeof(glyph_7)/sizeof(Stroke);return glyph_7;
case '8':n=sizeof(glyph_8)/sizeof(Stroke);return glyph_8;
case '9':n=sizeof(glyph_9)/sizeof(Stroke);return glyph_9;
case 'N':n=sizeof(glyph_N)/sizeof(Stroke);return glyph_N;
case 'R':n=sizeof(glyph_R)/sizeof(Stroke);return glyph_R;
case '-':n=sizeof(glyph_dash)/sizeof(Stroke);return glyph_dash;
case '.':n=sizeof(glyph_point)/sizeof(Stroke);return glyph_point;
default:n=0;return nullptr;}}
}}