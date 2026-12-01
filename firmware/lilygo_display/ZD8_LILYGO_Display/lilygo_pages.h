#pragma once

#include "raijin_render.h"

#include <cmath>
#include <cstdint>

// ZD8 LILYGO T-Display-S3 pages: Overview, Gear and the Wi-Fi join page.
//
// Pure software renderer for a fixed 320 x 170 landscape framebuffer of
// native-endian RGB565 pixels. No Arduino, TFT or eSPI dependency, no heap,
// no mutable globals, no loops without fixed bounds. Every pixel write goes
// through a bounds-checked helper.
//
// Data policy:
// - Only speed, RPM, gear, oil and coolant temperature are drawn. Pedal,
//   brake pressure and clutch fields are intentionally not shown until their
//   decodes are verified on this car.
// - Values are shown only while the link is Live or Loss and the field is
//   finite and plausible. Otherwise the page shows dashes on a hatch, never 0.
// - Polaris art direction: black background, white live values, yellow for
//   selection and caution, status colours always paired with a word.

namespace lilygo_ui {
namespace detail {

const int kW = 320;
const int kH = 170;

// Polaris tokens, RGB565.
const uint16_t kBg = 0x0000;     // #000000 pixels off
const uint16_t kInk = 0xFFFF;    // #FFFFFF live values
const uint16_t kDim = 0x8C72;    // #8B8F96 labels, units, dashes
const uint16_t kLine = 0x2145;   // #26282B dividers, empty segments, hatch
const uint16_t kEdge = 0x2965;   // #2A2E2C card borders
const uint16_t kPanel = 0x0861;  // #0B0F0D card fill
const uint16_t kYel = 0xFEA0;    // #FFD500 selection, caution
const uint16_t kGrn = 0x3EF0;    // #3DDC84 OK, live link
const uint16_t kRed = 0xC987;    // #C8323C hot, lost link
const uint16_t kIce = 0x7EBF;    // #7FD4FF cold, reverse

// ------------------------------------------------------------------ pixels

inline unsigned coverage(float f) {
  if (f <= 0.0f) return 0u;
  if (f >= 1.0f) return 255u;
  return static_cast<unsigned>(f * 255.0f + 0.5f);
}

inline uint16_t blend(uint16_t dst, uint16_t src, unsigned alpha) {
  if (alpha >= 255u) return src;
  if (alpha == 0u) return dst;
  const unsigned inv = 255u - alpha;
  const unsigned sr = src >> 11, sg = (src >> 5) & 63u, sb = src & 31u;
  const unsigned dr = dst >> 11, dg = (dst >> 5) & 63u, db = dst & 31u;
  const unsigned r = (sr * alpha + dr * inv + 127u) / 255u;
  const unsigned g = (sg * alpha + dg * inv + 127u) / 255u;
  const unsigned b = (sb * alpha + db * inv + 127u) / 255u;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline void put(uint16_t* px, int x, int y, uint16_t c, unsigned alpha = 255u) {
  if (x < 0 || y < 0 || x >= kW || y >= kH) return;
  uint16_t& d = px[y * kW + x];
  d = blend(d, c, alpha);
}

inline void fill(uint16_t* px, int x, int y, int w, int h, uint16_t c) {
  const int x0 = x < 0 ? 0 : x;
  const int y0 = y < 0 ? 0 : y;
  const int x1 = x + w > kW ? kW : x + w;
  const int y1 = y + h > kH ? kH : y + h;
  for (int yy = y0; yy < y1; ++yy) {
    uint16_t* row = px + yy * kW;
    for (int xx = x0; xx < x1; ++xx) row[xx] = c;
  }
}

inline void fillAlpha(uint16_t* px, int x, int y, int w, int h, uint16_t c, unsigned alpha) {
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx) put(px, xx, yy, c, alpha);
}

inline void clear(uint16_t* px) { fill(px, 0, 0, kW, kH, kBg); }

inline void frame(uint16_t* px, int x, int y, int w, int h, uint16_t c) {
  fill(px, x, y, w, 1, c);
  fill(px, x, y + h - 1, w, 1, c);
  fill(px, x, y, 1, h, c);
  fill(px, x + w - 1, y, 1, h, c);
}

inline void dashH(uint16_t* px, int x, int y, int w, uint16_t c) {
  for (int i = 0; i < w; ++i)
    if ((i % 6) < 3) put(px, x + i, y, c);
}

inline void dashV(uint16_t* px, int x, int y, int h, uint16_t c) {
  for (int i = 0; i < h; ++i)
    if ((i % 6) < 3) put(px, x, y + i, c);
}

// "No data" texture: a dark diagonal hatch anchored to screen coordinates.
inline void hatch(uint16_t* px, int x, int y, int w, int h, uint16_t c) {
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx)
      if (xx >= 0 && yy >= 0 && ((xx + yy) % 6) == 0) put(px, xx, yy, c);
}

// Polaris station card: square corners except a 45-degree chamfer top right.
inline void card(uint16_t* px, int x, int y, int w, int h, int chamfer, uint16_t fillC, uint16_t edgeC) {
  for (int r = 0; r < h; ++r) {
    const int cut = chamfer - r > 0 ? chamfer - r : 0;
    const int xr = x + w - 1 - cut;
    if (r == 0 || r == h - 1) {
      fill(px, x, y + r, xr - x + 1, 1, edgeC);
      continue;
    }
    fill(px, x + 1, y + r, xr - x - 1, 1, fillC);
    put(px, x, y + r, edgeC);
    put(px, xr, y + r, edgeC);
  }
}

// -------------------------------------------------------------- 5x7 font
// Full printable ASCII, column-major, bit 0 = top row. Tuned for
// credentials: slashed zero, serifed I, hooked l, flagged 1, distinct g/y.
// 0x7F is drawn as a degree sign. Other bytes render as a hollow box.

inline const uint8_t* glyph5x7(char ch) {
  static const uint8_t kFont[96 * 5] = {
      0x00, 0x00, 0x00, 0x00, 0x00,  // ' '
      0x00, 0x00, 0x5F, 0x00, 0x00,  // !
      0x00, 0x07, 0x00, 0x07, 0x00,  // "
      0x14, 0x7F, 0x14, 0x7F, 0x14,  // #
      0x24, 0x2A, 0x7F, 0x2A, 0x12,  // $
      0x23, 0x13, 0x08, 0x64, 0x62,  // %
      0x36, 0x49, 0x55, 0x22, 0x50,  // &
      0x00, 0x05, 0x03, 0x00, 0x00,  // '
      0x00, 0x1C, 0x22, 0x41, 0x00,  // (
      0x00, 0x41, 0x22, 0x1C, 0x00,  // )
      0x14, 0x08, 0x3E, 0x08, 0x14,  // *
      0x08, 0x08, 0x3E, 0x08, 0x08,  // +
      0x00, 0x50, 0x30, 0x00, 0x00,  // ,
      0x08, 0x08, 0x08, 0x08, 0x08,  // -
      0x00, 0x60, 0x60, 0x00, 0x00,  // .
      0x20, 0x10, 0x08, 0x04, 0x02,  // /
      0x3E, 0x51, 0x49, 0x45, 0x3E,  // 0 (slashed)
      0x00, 0x42, 0x7F, 0x40, 0x00,  // 1
      0x42, 0x61, 0x51, 0x49, 0x46,  // 2
      0x22, 0x41, 0x49, 0x49, 0x36,  // 3
      0x18, 0x14, 0x12, 0x7F, 0x10,  // 4
      0x27, 0x45, 0x45, 0x45, 0x39,  // 5
      0x3C, 0x4A, 0x49, 0x49, 0x30,  // 6
      0x01, 0x71, 0x09, 0x05, 0x03,  // 7
      0x36, 0x49, 0x49, 0x49, 0x36,  // 8
      0x06, 0x49, 0x49, 0x29, 0x1E,  // 9
      0x00, 0x36, 0x36, 0x00, 0x00,  // :
      0x00, 0x56, 0x36, 0x00, 0x00,  // ;
      0x08, 0x14, 0x22, 0x41, 0x00,  // <
      0x14, 0x14, 0x14, 0x14, 0x14,  // =
      0x00, 0x41, 0x22, 0x14, 0x08,  // >
      0x02, 0x01, 0x51, 0x09, 0x06,  // ?
      0x32, 0x49, 0x79, 0x41, 0x3E,  // @
      0x7E, 0x11, 0x11, 0x11, 0x7E,  // A
      0x7F, 0x49, 0x49, 0x49, 0x36,  // B
      0x3E, 0x41, 0x41, 0x41, 0x22,  // C
      0x7F, 0x41, 0x41, 0x22, 0x1C,  // D
      0x7F, 0x49, 0x49, 0x49, 0x41,  // E
      0x7F, 0x09, 0x09, 0x09, 0x01,  // F
      0x3E, 0x41, 0x49, 0x49, 0x7A,  // G
      0x7F, 0x08, 0x08, 0x08, 0x7F,  // H
      0x41, 0x41, 0x7F, 0x41, 0x41,  // I (full serifs)
      0x20, 0x40, 0x41, 0x3F, 0x01,  // J
      0x7F, 0x08, 0x14, 0x22, 0x41,  // K
      0x7F, 0x40, 0x40, 0x40, 0x40,  // L
      0x7F, 0x02, 0x0C, 0x02, 0x7F,  // M
      0x7F, 0x04, 0x08, 0x10, 0x7F,  // N
      0x3E, 0x41, 0x41, 0x41, 0x3E,  // O
      0x7F, 0x09, 0x09, 0x09, 0x06,  // P
      0x3E, 0x41, 0x51, 0x21, 0x5E,  // Q
      0x7F, 0x09, 0x19, 0x29, 0x46,  // R
      0x46, 0x49, 0x49, 0x49, 0x31,  // S
      0x01, 0x01, 0x7F, 0x01, 0x01,  // T
      0x3F, 0x40, 0x40, 0x40, 0x3F,  // U
      0x1F, 0x20, 0x40, 0x20, 0x1F,  // V
      0x3F, 0x40, 0x38, 0x40, 0x3F,  // W
      0x63, 0x14, 0x08, 0x14, 0x63,  // X
      0x07, 0x08, 0x70, 0x08, 0x07,  // Y
      0x61, 0x51, 0x49, 0x45, 0x43,  // Z
      0x00, 0x7F, 0x41, 0x41, 0x00,  // [
      0x02, 0x04, 0x08, 0x10, 0x20,  // backslash
      0x00, 0x41, 0x41, 0x7F, 0x00,  // ]
      0x04, 0x02, 0x01, 0x02, 0x04,  // ^
      0x40, 0x40, 0x40, 0x40, 0x40,  // _
      0x00, 0x01, 0x02, 0x04, 0x00,  // `
      0x20, 0x54, 0x54, 0x54, 0x78,  // a
      0x7F, 0x48, 0x44, 0x44, 0x38,  // b
      0x38, 0x44, 0x44, 0x44, 0x20,  // c
      0x38, 0x44, 0x44, 0x48, 0x7F,  // d
      0x38, 0x54, 0x54, 0x54, 0x18,  // e
      0x08, 0x7E, 0x09, 0x01, 0x02,  // f
      0x0C, 0x52, 0x52, 0x52, 0x3E,  // g
      0x7F, 0x08, 0x04, 0x04, 0x78,  // h
      0x00, 0x44, 0x7D, 0x40, 0x00,  // i
      0x20, 0x40, 0x44, 0x3D, 0x00,  // j
      0x00, 0x7F, 0x10, 0x28, 0x44,  // k
      0x00, 0x01, 0x3F, 0x40, 0x00,  // l (hooked)
      0x7C, 0x04, 0x18, 0x04, 0x78,  // m
      0x7C, 0x08, 0x04, 0x04, 0x78,  // n
      0x38, 0x44, 0x44, 0x44, 0x38,  // o
      0x7C, 0x14, 0x14, 0x14, 0x08,  // p
      0x08, 0x14, 0x14, 0x18, 0x7C,  // q
      0x7C, 0x08, 0x04, 0x04, 0x08,  // r
      0x48, 0x54, 0x54, 0x54, 0x20,  // s
      0x04, 0x3F, 0x44, 0x40, 0x20,  // t
      0x3C, 0x40, 0x40, 0x20, 0x7C,  // u
      0x1C, 0x20, 0x40, 0x20, 0x1C,  // v
      0x3C, 0x40, 0x30, 0x40, 0x3C,  // w
      0x44, 0x28, 0x10, 0x28, 0x44,  // x
      0x4C, 0x50, 0x20, 0x10, 0x0C,  // y
      0x44, 0x64, 0x54, 0x4C, 0x44,  // z
      0x00, 0x08, 0x36, 0x41, 0x00,  // {
      0x00, 0x00, 0x7F, 0x00, 0x00,  // |
      0x00, 0x41, 0x36, 0x08, 0x00,  // }
      0x08, 0x04, 0x08, 0x10, 0x08,  // ~
      0x00, 0x06, 0x09, 0x09, 0x06,  // 0x7F: degree sign
  };
  static const uint8_t kBox[5] = {0x7F, 0x41, 0x41, 0x41, 0x7F};
  const unsigned u = static_cast<unsigned char>(ch);
  if (u < 0x20u || u > 0x7Fu) return kBox;
  return kFont + (u - 0x20u) * 5u;
}

inline int textLen(const char* s, int cap = 128) {
  if (s == nullptr) return 0;
  int n = 0;
  while (n < cap && s[n] != '\0') ++n;
  return n;
}

inline bool same(const char* a, const char* b) {
  if (a == nullptr || b == nullptr) return false;
  int i = 0;
  while (i < 64 && a[i] != '\0' && a[i] == b[i]) ++i;
  return a[i] == b[i];
}

inline int glyphWidth(int scale, bool bold) { return 5 * scale + (bold ? 1 : 0); }
inline int advance(int scale, bool bold, int track) { return 6 * scale + (bold ? 1 : 0) + track; }

inline int textWidth(const char* s, int scale, bool bold, int track) {
  const int n = textLen(s);
  return n > 0 ? (n - 1) * advance(scale, bold, track) + glyphWidth(scale, bold) : 0;
}

inline void drawChar(uint16_t* px, int x, int y, char ch, int scale, uint16_t c, bool bold) {
  const uint8_t* g = glyph5x7(ch);
  for (int col = 0; col < 5; ++col)
    for (int row = 0; row < 7; ++row)
      if (g[col] & (1u << row)) fill(px, x + col * scale, y + row * scale, scale + (bold ? 1 : 0), scale, c);
}

inline int drawText(uint16_t* px, int x, int y, const char* s, int scale, uint16_t c, bool bold, int track) {
  const int n = textLen(s);
  for (int i = 0; i < n; ++i) {
    drawChar(px, x, y, s[i], scale, c, bold);
    x += advance(scale, bold, track);
  }
  return x;
}

// LABEL role: 7 px semibold uppercase, tracked by one pixel.
inline int label(uint16_t* px, int x, int y, const char* s, uint16_t c) { return drawText(px, x, y, s, 1, c, true, 1); }
inline int labelWidth(const char* s) { return textWidth(s, 1, true, 1); }

// ------------------------------------------------------- BLOCK numerals
// Segment numerals on a 60 x 100 cell: 16-unit strokes, 45-degree mitred
// joins with a 3-unit gap (which also chamfers the outer corners), and a
// 7-degree forward slant like the Polaris logo. N and R add a diagonal.
// Edges are anti-aliased horizontally.

struct Pt {
  float x;
  float y;
};

const float kCellW = 60.0f;
const float kCellH = 100.0f;
const float kPitch = 76.0f;
const float kSlant = 0.1228f;  // tan(7 deg)

inline void span(uint16_t* px, int y, float xl, float xr, uint16_t c) {
  if (y < 0 || y >= kH) return;
  if (xl < 0.0f) xl = 0.0f;
  if (xr > static_cast<float>(kW)) xr = static_cast<float>(kW);
  if (xr <= xl) return;
  const int il = static_cast<int>(xl);
  const int ir = static_cast<int>(xr);
  if (il == ir) {
    put(px, il, y, c, coverage(xr - xl));
    return;
  }
  put(px, il, y, c, coverage(static_cast<float>(il + 1) - xl));
  for (int x = il + 1; x < ir; ++x) put(px, x, y, c);
  if (xr > static_cast<float>(ir)) put(px, ir, y, c, coverage(xr - static_cast<float>(ir)));
}

inline void fillConvex(uint16_t* px, const Pt* v, int n, uint16_t c) {
  if (n < 3) return;
  float top = v[0].y, bottom = v[0].y;
  for (int i = 1; i < n; ++i) {
    if (v[i].y < top) top = v[i].y;
    if (v[i].y > bottom) bottom = v[i].y;
  }
  int y0 = static_cast<int>(std::floor(top));
  int y1 = static_cast<int>(std::ceil(bottom));
  if (y0 < 0) y0 = 0;
  if (y1 > kH) y1 = kH;
  for (int y = y0; y < y1; ++y) {
    const float yc = static_cast<float>(y) + 0.5f;
    float xl = 0.0f, xr = 0.0f;
    bool hit = false;
    for (int i = 0; i < n; ++i) {
      const Pt& a = v[i];
      const Pt& b = v[(i + 1) % n];
      if ((a.y <= yc && b.y > yc) || (b.y <= yc && a.y > yc)) {
        const float x = a.x + (yc - a.y) * (b.x - a.x) / (b.y - a.y);
        if (!hit) {
          xl = x;
          xr = x;
          hit = true;
        } else {
          if (x < xl) xl = x;
          if (x > xr) xr = x;
        }
      }
    }
    if (hit) span(px, y, xl, xr, c);
  }
}

// Index 0..6 = segments a..g, 7 = N diagonal, 8 = R leg.
inline const Pt* blockSegment(int index, int& count) {
  static const Pt kA[] = {{3, 0}, {57, 0}, {41, 16}, {19, 16}};
  static const Pt kB[] = {{60, 3}, {60, 39}, {52, 47}, {44, 39}, {44, 19}};
  static const Pt kC[] = {{60, 61}, {60, 97}, {44, 81}, {44, 61}, {52, 53}};
  static const Pt kD[] = {{19, 84}, {41, 84}, {57, 100}, {3, 100}};
  static const Pt kE[] = {{0, 61}, {8, 53}, {16, 61}, {16, 81}, {0, 97}};
  static const Pt kF[] = {{0, 3}, {16, 19}, {16, 39}, {8, 47}, {0, 39}};
  static const Pt kG[] = {{11, 50}, {19, 42}, {41, 42}, {49, 50}, {41, 58}, {19, 58}};
  static const Pt kNDiag[] = {{19, 3}, {32, 3}, {41, 97}, {28, 97}};
  static const Pt kRLeg[] = {{27, 61}, {40, 61}, {59, 100}, {46, 100}};
  switch (index) {
    case 0: count = 4; return kA;
    case 1: count = 5; return kB;
    case 2: count = 5; return kC;
    case 3: count = 4; return kD;
    case 4: count = 5; return kE;
    case 5: count = 5; return kF;
    case 6: count = 6; return kG;
    case 7: count = 4; return kNDiag;
    case 8: count = 4; return kRLeg;
    default: count = 0; return kA;
  }
}

inline uint8_t blockMask(char ch, bool& diag, bool& leg) {
  diag = false;
  leg = false;
  switch (ch) {
    case '0': return 0x3F;
    case '1': return 0x06;
    case '2': return 0x5B;
    case '3': return 0x4F;
    case '4': return 0x66;
    case '5': return 0x6D;
    case '6': return 0x7D;
    case '7': return 0x07;
    case '8': return 0x7F;
    case '9': return 0x6F;
    case '-': return 0x40;
    case 'N': diag = true; return 0x36;
    case 'R': leg = true; return 0x73;
    default: return 0x00;
  }
}

inline void blockGlyph(uint16_t* px, float x, float y, float h, char ch, uint16_t c) {
  bool diag = false, leg = false;
  const uint8_t mask = blockMask(ch, diag, leg);
  const float s = h / kCellH;
  for (int i = 0; i < 9; ++i) {
    const bool on = i < 7 ? (mask & (1u << i)) != 0 : (i == 7 ? diag : leg);
    if (!on) continue;
    int n = 0;
    const Pt* src = blockSegment(i, n);
    if (n > 6) n = 6;
    Pt v[6];
    for (int k = 0; k < n; ++k) {
      v[k].x = x + (src[k].x + (kCellH - src[k].y) * kSlant) * s;
      v[k].y = y + src[k].y * s;
    }
    fillConvex(px, v, n, c);
  }
}

inline float blockWidth(const char* s, float h) {
  const int n = textLen(s, 16);
  if (n == 0) return 0.0f;
  return (static_cast<float>(n - 1) * kPitch + kCellW + kCellH * kSlant) * (h / kCellH);
}

inline void blockText(uint16_t* px, float x, float y, float h, const char* s, uint16_t c) {
  const int n = textLen(s, 16);
  const float step = kPitch * h / kCellH;
  for (int i = 0; i < n; ++i) blockGlyph(px, x + static_cast<float>(i) * step, y, h, s[i], c);
}

inline void blockRight(uint16_t* px, float right, float y, float h, const char* s, uint16_t c) {
  blockText(px, right - blockWidth(s, h), y, h, s, c);
}

// ------------------------------------------------------------------ data

inline void formatInt(long value, char* out, int cap) {
  if (out == nullptr || cap <= 0) return;
  char tmp[12];
  int n = 0;
  const bool neg = value < 0;
  unsigned long u = neg ? static_cast<unsigned long>(-(value + 1)) + 1ul : static_cast<unsigned long>(value);
  do {
    tmp[n++] = static_cast<char>('0' + static_cast<int>(u % 10ul));
    u /= 10ul;
  } while (u != 0ul && n < 11);
  int len = 0;
  if (neg && len < cap - 1) out[len++] = '-';
  while (n > 0 && len < cap - 1) out[len++] = tmp[--n];
  out[len] = '\0';
}

inline long roundTo(double v, double step) {
  return static_cast<long>(std::floor(v / step + 0.5)) * static_cast<long>(step);
}

inline bool linkFresh(raijin::Link link) {
  return link == raijin::Link::Live || link == raijin::Link::Loss;
}

inline bool plausible(double v, double lo, double hi) {
  return std::isfinite(v) && v >= lo && v <= hi;
}

inline char gearOf(const raijin::Screen& screen) {
  if (screen.view.reverse) return 'R';
  const char g = screen.view.gear;
  if (g == 'N' || g == 'R' || (g >= '1' && g <= '6')) return g;
  return '-';
}

struct Band {
  uint16_t color;
  const char* word;
};

// Bands follow the v0.3.4 display policy: below okFrom COLD, then OK, WARM, HOT.
inline Band bandOf(double v, double okFrom, double warmFrom, double hotFrom) {
  Band b = {kRed, "HOT"};
  if (v < okFrom) {
    b.color = kIce;
    b.word = "COLD";
  } else if (v < warmFrom) {
    b.color = kGrn;
    b.word = "OK";
  } else if (v < hotFrom) {
    b.color = kYel;
    b.word = "WARM";
  }
  return b;
}

// ------------------------------------------------------------ components

inline int chip(uint16_t* px, int right, int y, const char* text, uint16_t ink, uint16_t box, bool filled) {
  const int w = labelWidth(text) + 10;
  const int x = right - w;
  if (filled) fill(px, x, y, w, 13, box);
  else frame(px, x, y, w, 13, box);
  label(px, x + 5, y + 3, text, ink);
  return x;
}

inline int linkChip(uint16_t* px, int right, int y, raijin::Link link) {
  switch (link) {
    case raijin::Link::Live: return chip(px, right, y, "LIVE", kBg, kGrn, true);
    case raijin::Link::Loss: return chip(px, right, y, "LOSS", kBg, kYel, true);
    case raijin::Link::Stale: return chip(px, right, y, "STALE", kBg, kYel, true);
    case raijin::Link::Lost: return chip(px, right, y, "NO LINK", kInk, kRed, true);
    default: return chip(px, right, y, "WAIT", kDim, kEdge, false);
  }
}

inline int sourceChip(uint16_t* px, int right, int y, const char* source) {
  if (same(source, "gateway")) return chip(px, right, y, "GATEWAY", kDim, kEdge, false);
  if (same(source, "usb")) return chip(px, right, y, "USB REPLAY", kYel, kYel, false);
  if (same(source, "demo")) return chip(px, right, y, "DEMO", kBg, kYel, true);
  return chip(px, right, y, "SOURCE ?", kDim, kEdge, false);
}

// Top bar: page marks (Overview, Gear, RAIJIN), title, source and link chips.
inline void topBar(uint16_t* px, const char* title, int page, raijin::Link link, const char* source) {
  for (int i = 0; i < 3; ++i) fill(px, 12 + i * 11, 8, 8, 3, i == page ? kYel : kLine);
  label(px, 50, 6, title, kInk);
  const int left = linkChip(px, 308, 3, link);
  sourceChip(px, left - 6, 3, source);
  dashH(px, 0, 19, kW, kLine);
}

// 15 segments of 500 RPM; yellow from 6000, red from 7000.
inline void rpmBar(uint16_t* px, int x, int y, int w, int h, double rpm, bool valid) {
  const int segments = 15;
  for (int i = 0; i < segments; ++i) {
    const int x0 = x + (i * (w + 2)) / segments;
    const int x1 = x + ((i + 1) * (w + 2)) / segments - 2;
    const uint16_t zone = i >= 14 ? kRed : (i >= 12 ? kYel : kInk);
    const bool lit = valid && rpm >= static_cast<double>(i) * 500.0 + 250.0;
    if (lit) {
      fill(px, x0, y, x1 - x0, h, zone);
    } else {
      fill(px, x0, y, x1 - x0, h, kLine);
      if (i >= 12) fillAlpha(px, x0, y + h - 2, x1 - x0, 2, zone, 150u);
    }
  }
}

inline void tempCell(uint16_t* px, int x, int y, int w, int h, const char* name, double value, bool fresh,
                     double okFrom, double warmFrom, double hotFrom) {
  card(px, x, y, w, h, 8, kPanel, kEdge);
  label(px, x + 10, y + 4, name, kDim);
  const float valueRight = static_cast<float>(x + w - 26);
  const float valueY = static_cast<float>(y + 4);
  const float valueH = 16.0f;
  if (fresh && plausible(value, -40.0, 200.0)) {
    const Band b = bandOf(value, okFrom, warmFrom, hotFrom);
    fill(px, x + 1, y + 1, 3, h - 2, b.color);
    label(px, x + 10, y + 14, b.word, b.color);
    char buf[8];
    formatInt(roundTo(value, 1.0), buf, 8);
    blockRight(px, valueRight, valueY, valueH, buf, kInk);
  } else {
    hatch(px, x + 78, y + 3, w - 104, h - 6, kLine);
    label(px, x + 10, y + 14, "NO DATA", kDim);
    blockRight(px, valueRight, valueY, valueH, "--", kDim);
  }
  label(px, x + w - 21, y + 4, "\x7F" "C", kDim);
}

// ------------------------------------------------------------------ pages

inline void drawOverview(uint16_t* px, const raijin::Screen& screen, const char* source) {
  const raijin::Link link = screen.view.link;
  const bool fresh = linkFresh(link);
  topBar(px, "OVERVIEW", 0, link, source);

  // Speed, BLOCK 66 px.
  label(px, 12, 26, "SPEED", kDim);
  const double speed = screen.view.speed;
  if (fresh && plausible(speed, 0.0, 400.0)) {
    char buf[8];
    formatInt(roundTo(speed, 1.0), buf, 8);
    blockRight(px, 178.0f, 38.0f, 66.0f, buf, kInk);
  } else {
    hatch(px, 12, 38, 168, 66, kLine);
    blockRight(px, 178.0f, 38.0f, 66.0f, "--", kDim);
  }
  label(px, 184, 97, "KM/H", kDim);

  // Gear card.
  card(px, 222, 24, 86, 82, 12, kPanel, kEdge);
  label(px, 230, 30, "GEAR", kDim);
  const char g = fresh ? gearOf(screen) : '-';
  const char gs[2] = {g, '\0'};
  const float gh = 56.0f;
  const float gx = 222.0f + (86.0f - blockWidth(gs, gh)) * 0.5f;
  if (!fresh) {
    hatch(px, 224, 42, 82, 62, kLine);
    blockText(px, gx, 44.0f, gh, gs, kDim);
  } else if (g == '-' || g == 'N') {
    // Neutral and the gap between gears stay blank so the card does not flash during shifts.
  } else {
    uint16_t col = g == 'R' ? kIce : kInk;
    if (screen.view.dim) {
      col = kDim;
      label(px, 262, 30, "HELD", kDim);
    }
    blockText(px, gx, 44.0f, gh, gs, col);
  }

  // RPM value and bar. Shown to the nearest 10 RPM.
  const double rpm = screen.view.rpm;
  const bool rpmOk = fresh && plausible(rpm, 0.0, 9000.0);
  if (rpmOk) {
    char buf[8];
    formatInt(roundTo(rpm, 10.0), buf, 8);
    blockRight(px, 86.0f, 113.0f, 24.0f, buf, kInk);
  } else {
    hatch(px, 12, 112, 76, 26, kLine);
    blockRight(px, 86.0f, 113.0f, 24.0f, "--", kDim);
  }
  label(px, 98, 113, "RPM", kDim);
  label(px, 98 + (12 * 212) / 15 + 3, 113, "6", kDim);
  label(px, 98 + (14 * 212) / 15 + 3, 113, "7", kDim);
  rpmBar(px, 98, 124, 210, 14, rpm, rpmOk);

  // Temperatures.
  tempCell(px, 12, 144, 144, 24, "OIL", screen.view.oil, fresh, 80.0, 120.0, 130.0);
  tempCell(px, 164, 144, 144, 24, "COOLANT", screen.view.cool, fresh, 80.0, 105.0, 115.0);
}

inline void drawGearPage(uint16_t* px, const raijin::Screen& screen, const char* source) {
  const raijin::Link link = screen.view.link;
  const bool fresh = linkFresh(link);
  topBar(px, "GEAR", 1, link, source);

  const char g = fresh ? gearOf(screen) : '-';
  // Neutral and the gap between gears stay blank so the page does not flash during shifts.
  const bool blank = fresh && (g == '-' || g == 'N');
  const bool held = !blank && g != '-' && screen.view.dim;

  // Gear tape, R N 1-6. Neutral is never highlighted.
  static const char kTape[8] = {'R', 'N', '1', '2', '3', '4', '5', '6'};
  for (int i = 0; i < 8; ++i) {
    const int ry = 26 + i * 17;
    const char t[2] = {kTape[i], '\0'};
    if (kTape[i] == g && !blank) {
      if (held) {
        frame(px, 12, ry, 20, 15, kDim);
        drawText(px, 19, ry + 4, t, 1, kDim, true, 0);
      } else {
        fill(px, 12, ry, 20, 15, g == 'R' ? kIce : kYel);
        drawText(px, 19, ry + 4, t, 1, kBg, true, 0);
      }
    } else {
      drawText(px, 19, ry + 4, t, 1, kDim, true, 0);
    }
  }

  // Large gear glyph, BLOCK 132 px.
  const char gs[2] = {g, '\0'};
  const float gh = 132.0f;
  const float gx = 100.0f - blockWidth(gs, gh) * 0.5f;
  if (!fresh) {
    hatch(px, 40, 28, 120, 132, kLine);
    blockText(px, gx, 28.0f, gh, gs, kDim);
  } else if (!blank) {
    blockText(px, gx, 28.0f, gh, gs, held ? kDim : (g == 'R' ? kIce : kInk));
  }

  dashV(px, 166, 26, 136, kLine);

  // RPM, BLOCK 38 px, with bar.
  const double rpm = screen.view.rpm;
  const bool rpmOk = fresh && plausible(rpm, 0.0, 9000.0);
  label(px, 176, 28, "RPM", kDim);
  if (rpmOk) {
    char buf[8];
    formatInt(roundTo(rpm, 10.0), buf, 8);
    blockRight(px, 308.0f, 40.0f, 38.0f, buf, kInk);
  } else {
    hatch(px, 176, 38, 132, 42, kLine);
    blockRight(px, 308.0f, 40.0f, 38.0f, "--", kDim);
  }
  rpmBar(px, 176, 86, 132, 10, rpm, rpmOk);

  // Speed, BLOCK 30 px.
  label(px, 176, 106, "SPEED", kDim);
  label(px, 308 - labelWidth("KM/H"), 106, "KM/H", kDim);
  const double speed = screen.view.speed;
  if (fresh && plausible(speed, 0.0, 400.0)) {
    char buf[8];
    formatInt(roundTo(speed, 1.0), buf, 8);
    blockRight(px, 308.0f, 118.0f, 30.0f, buf, kInk);
  } else {
    hatch(px, 176, 116, 132, 34, kLine);
    blockRight(px, 308.0f, 118.0f, 30.0f, "--", kDim);
  }

  // Caption: one word on the gear state, never invented. Nothing for neutral or between gears.
  if (held) label(px, 176, 157, "GEAR HELD", kDim);
  else if (g == 'R') label(px, 176, 157, "REVERSE", kIce);
}

inline int joinStep(uint16_t* px, int y, const char* number, const char* text) {
  label(px, 12, y, number, kYel);
  label(px, 24, y, text, kDim);
  return y + 11;
}

// Password in grouped cells of four. Picks the largest scale that fits:
// scale 3 up to 2 lines, scale 2 up to 3 lines, otherwise scale 1.
// Spaces are drawn as a visible bracket. Returns the block height.
inline int drawSecret(uint16_t* px, int x, int y, int maxW, const char* s) {
  const int n = textLen(s, 64);
  if (n == 0) {
    label(px, x, y, "NO PASSWORD", kDim);
    return 12;
  }
  const int scales[3] = {3, 2, 1};
  const int maxLines[3] = {2, 3, 4};
  int scale = 1, perLine = 4, groupGap = 2;
  for (int k = 0; k < 3; ++k) {
    const int sc = scales[k];
    const int gap = 2 * sc;
    const int groups = (maxW + gap) / (4 * 6 * sc + gap);
    const int cpl = groups * 4;
    if (cpl <= 0) continue;
    scale = sc;
    perLine = cpl;
    groupGap = gap;
    if ((n + cpl - 1) / cpl <= maxLines[k]) break;
  }
  const int adv = 6 * scale;
  const int lineH = 7 * scale + 5;
  int lines = 0;
  for (int i = 0; i < n; ++i) {
    const int line = i / perLine;
    if (line >= 4) break;
    const int col = i % perLine;
    const int cx = x + col * adv + (col / 4) * groupGap;
    const int cy = y + line * lineH;
    fill(px, cx - 1, cy - 1, 5 * scale + 1, 7 * scale + 2, kLine);
    if (s[i] == ' ') {
      fill(px, cx, cy + 6 * scale, 5 * scale, scale, kDim);
      fill(px, cx, cy + 5 * scale, scale, scale, kDim);
      fill(px, cx + 4 * scale, cy + 5 * scale, scale, scale, kDim);
    } else {
      drawChar(px, cx, cy, s[i], scale, kInk, false);
    }
    lines = line + 1;
  }
  return lines * lineH;
}

}  // namespace detail

// Overview when gearPage is false, Gear when true. The RAIJIN game page is
// drawn elsewhere. source: "gateway", "usb" (recorded bench replay) or "demo".
inline void drawPage(uint16_t* pixels, const raijin::Screen& screen, bool gearPage, const char* source) {
  if (pixels == nullptr) return;
  detail::clear(pixels);
  if (gearPage) detail::drawGearPage(pixels, screen, source);
  else detail::drawOverview(pixels, screen, source);
}

// Physical-only join page: network, password, remote URL, how to close.
inline void drawJoin(uint16_t* pixels, const char* network, const char* password) {
  using namespace detail;
  if (pixels == nullptr) return;
  clear(pixels);

  fill(pixels, 12, 4, 3, 12, kYel);
  label(pixels, 22, 6, "JOIN REMOTE", kInk);
  dashH(pixels, 0, 19, kW, kLine);

  int y = joinStep(pixels, 25, "1", "WI-FI NETWORK");
  if (textLen(network, 64) == 0) {
    label(pixels, 12, y, "--", kDim);
    y += 7;
  } else {
    const int sc = textWidth(network, 2, false, 0) <= 296 ? 2 : 1;
    drawText(pixels, 12, y, network, sc, kInk, false, 0);
    y += 7 * sc;
  }
  y += 7;

  const int pwLen = textLen(password, 64);
  const int pwLabelY = y;
  y = joinStep(pixels, y, "2", "PASSWORD");
  if (pwLen > 0) {
    char count[16];
    formatInt(pwLen, count, 4);
    int k = textLen(count, 4);
    const char* suffix = pwLen == 1 ? " CHAR" : " CHARS";
    for (int i = 0; suffix[i] != '\0' && k < 15; ++i) count[k++] = suffix[i];
    count[k] = '\0';
    label(pixels, 308 - labelWidth(count), pwLabelY, count, kDim);
  }
  y += drawSecret(pixels, 13, y, 294, password);
  y += 3;

  y = joinStep(pixels, y, "3", "OPEN IN SAFARI");
  drawText(pixels, 12, y, "http://192.168.4.1", 2, kYel, false, 0);

  frame(pixels, 12, 157, 9, 9, kDim);
  fill(pixels, 15, 160, 3, 3, kDim);
  label(pixels, 28, 158, "TAP GPIO0 TO CLOSE", kDim);
}

}  // namespace lilygo_ui
