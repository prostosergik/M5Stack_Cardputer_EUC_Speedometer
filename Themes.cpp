// Themes.cpp: definitions for the EUC display.
#include "Themes.h"
#include <math.h>

// ---------- colours ----------
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
const uint16_t C_BG         = TFT_BLACK;
const uint16_t C_BLUE       = rgb(20, 150, 255);
const uint16_t C_CYAN       = rgb(150, 220, 255);
const uint16_t C_WHITE      = rgb(230, 240, 255);
const uint16_t C_DIM        = rgb(30, 45, 70);
const uint16_t C_GREEN      = rgb(40, 230, 120);
const uint16_t C_ORANGE     = rgb(255, 170, 30);
const uint16_t C_PURPLE     = rgb(180, 60, 255);
const uint16_t C_RED        = rgb(255, 60, 80);
const uint16_t C_LIME       = rgb(170, 230, 60);
const uint16_t C_BAT_ORANGE = rgb(255, 120, 20);
const uint16_t C_REDISH     = rgb(255, 130, 60);

// ---------- fonts ----------
static const lgfx::GFXfont* FREE_SANS_FONT   = &lgfx::fonts::FreeSansBold9pt7b;
static const lgfx::GFXfont* FREE_SANS_FONT_12 = &lgfx::fonts::FreeSansBold12pt7b;
static const lgfx::IFont*  FREE_SANS_FONT_24 = &lgfx::fonts::FreeSansBold24pt7b;
static const lgfx::IFont*   SEVEN_DIGIT_FONT = &lgfx::fonts::Font7;
// ---------- colour rules ----------
uint16_t batColor(int p) {
  if (p < 15) return C_RED;
  if (p < 30) return C_BAT_ORANGE;
  if (p < 50) return C_LIME;
  return C_GREEN;
}

uint16_t tempColor(int c) {
  if (c < 40) return C_ORANGE;
  if (c < 60) return C_REDISH;
  return C_RED;
}

// ---------- UiText ----------
void UiText::invalidate() { drawn = false; }

bool UiText::show(const String& s, uint16_t col) {
  if (drawn && s == last && col == lastCol) return false;

  auto& g = M5Cardputer.Display;
  if (font) { g.setFont(font); g.setTextSize(scaleFont ? size : 1); }
  else      { g.setFont(nullptr); g.setTextSize(size); }
  g.setTextDatum(TL_DATUM);
  g.setTextColor(col, C_BG);

  int tw = g.textWidth(s);
  int clearH = max((int)h, (int)g.fontHeight());
  g.fillRect(x, y, w, clearH, C_BG);

  int tx = x;
  if (align == AL_CENTER) tx = x + (w - tw) / 2;
  if (align == AL_RIGHT)  tx = x + w - tw;
  g.drawString(s, tx, y);

  last = s; lastCol = col; drawn = true;
  return true;
}

// ---------- UiVBar ----------
void UiVBar::invalidate() { drawn = false; }

void UiVBar::draw(float frac, uint16_t col) {
  auto& g = M5Cardputer.Display;
  int bottom = y + h;
  if (!drawn) {
    g.fillRect(x, y, w, h, C_DIM);
    lit = 0;
    color = col;
    drawn = true;
  }
  if (col != color) {
    g.fillRect(x, bottom - lit, w, lit, col);
    color = col;
  }
  int px = (int)roundf(constrain(frac, 0.0f, 1.0f) * h);
  if (px == lit) return;
  if (px > lit) g.fillRect(x, bottom - px, w, px - lit, color);
  else          g.fillRect(x, bottom - lit, w, lit - px, C_DIM);
  lit = px;
}

// ---------- UiHBar ----------
void UiHBar::invalidate() { drawn = false; }

void UiHBar::draw(float frac, uint16_t col) {
  auto& g = M5Cardputer.Display;
  if (!drawn) {
    g.fillRect(x, y, w, h, C_DIM);
    lit = 0;
    color = col;
    drawn = true;
  }
  if (col != color) {
    g.fillRect(x, y, lit, h, col);
    color = col;
  }
  int px = (int)roundf(constrain(frac, 0.0f, 1.0f) * w);
  if (px == lit) return;
  if (px > lit) g.fillRect(x + lit, y, px - lit, h, color);
  else          g.fillRect(x + px, y, lit - px, h, C_DIM);
  lit = px;
}

// ---------- UiBatIcon ----------
void UiBatIcon::invalidate() { last = -1; }
void UiBatIcon::draw(int lvl, uint16_t col) {
  lvl = constrain(lvl, 0, 100);
  if (lvl == last && col == lastCol) return;

  auto& g = M5Cardputer.Display;
  const int X = 205, Y = 4, W = 25, H = 12, INSET = 2;

  g.fillRect(198, 0, 42, 19, C_BG);
  g.drawRect(X, Y, W, H, C_WHITE);
  g.fillRect(X + W, Y + 3, 3, 4, C_WHITE);

  int fillW = (lvl * (W - 2 * INSET)) / 100;
  if (fillW > 0) g.fillRect(X + INSET, Y + INSET, fillW, H - 2 * INSET, col);

  last = lvl;
  lastCol = col;
}

// ---------- ClassicTheme ----------
// Positions are the same as the version you signed off on.
// Member initialisation happens here so Themes.h stays declarations only.
static ClassicTheme* dummy = nullptr;  // (not used; see constructor below)

void ClassicTheme::invalidateAll() {
  fTitle.invalidate(); fTotal.invalidate(); fRide.invalidate(); fCardBat.invalidate();
  fSpeed.invalidate(); fKph.invalidate(); fPwm.invalidate();
  fTemp.invalidate(); fBat.invalidate();
  vTemp.invalidate(); vBat.invalidate(); hPwm.invalidate();
  icon.invalidate();
}

void ClassicTheme::drawTemp(int c, uint16_t col) {
  String s = String(c);
  if (!fTemp.show(s, col)) return;
  auto& g = M5Cardputer.Display;
  g.setFont(FREE_SANS_FONT);
  g.setTextSize(1);
  int x = fTemp.x + g.textWidth(s) + 3;
  g.drawCircle(x + 2, fTemp.y + 3, 2, col);
}

void ClassicTheme::drawPercent(int p, uint16_t col) {
  String s = String(p);
  if (fBat.drawn && s == fBat.last && col == fBat.lastCol) return;

  auto& g = M5Cardputer.Display;
  g.setFont(FREE_SANS_FONT);
  g.setTextSize(1);
  g.setTextDatum(TL_DATUM);
  g.setTextColor(col, C_BG);

  const int GAP = 3;
  const int SYM_W = 7;
  int right = g.width();              // 240
  int sx = right - SYM_W;             // % sign: 233..239
  int numW = g.textWidth(s);
  int x0 = sx - GAP - numW;

  g.fillRect(fBat.x, fBat.y, right - fBat.x,
             max((int)fBat.h, (int)g.fontHeight()), C_BG);
  g.drawString(s, x0, fBat.y);

  int sy = fBat.y + 1;
  g.drawCircle(sx + 1, sy + 1, 1, col);
  g.drawCircle(sx + 5, sy + 5, 1, col);
  g.drawLine(sx + 6, sy, sx, sy + 6, col);

  fBat.last = s;
  fBat.lastCol = col;
  fBat.drawn = true;
}

void ClassicTheme::enter() {
  // Your aligned values, from the pre-theme sketch
  fTitle   = UiText{30,   2, 150, 18, 2, nullptr,          AL_LEFT};
  fTotal   = UiText{6,  111,  72, 20, 2, FREE_SANS_FONT,   AL_LEFT};
  fRide    = UiText{88, 111,  72, 20, 2, FREE_SANS_FONT,   AL_LEFT};
  fCardBat = UiText{168,111,  64, 20, 2, FREE_SANS_FONT,   AL_LEFT};
  fSpeed   = UiText{60,  24, 120, 44, 1, SEVEN_DIGIT_FONT, AL_CENTER};
  fKph     = UiText{180, 43,  36, 10, 1, nullptr,          AL_LEFT};
  fPwm     = UiText{60,  76, 120, 14, 1, nullptr,          AL_CENTER};
  fTemp    = UiText{4,   22,  80, 16, 2, FREE_SANS_FONT,   AL_LEFT};
  fBat     = UiText{152, 22,  80, 16, 2, FREE_SANS_FONT,   AL_RIGHT};
  vTemp    = UiVBar{8,   42, 20, 40};
  vBat     = UiVBar{212, 42, 20, 40};
  hPwm     = UiHBar{8,   86, 224, 7};

  auto& g = M5Cardputer.Display;
  g.fillScreen(C_BG);

  // header
  g.drawCircle(16, 10, 8, C_BLUE);
  g.drawCircle(16, 10, 5, C_BLUE);
  g.drawFastHLine(3, 20, 234, C_BLUE);

  // bottom row
  g.setFont(nullptr);
  g.setTextSize(1);
  g.setTextDatum(TL_DATUM);
  g.drawFastHLine(3, 97, 234, C_BLUE);
  g.drawFastVLine(84, 100, 28, C_BLUE);
  g.drawFastVLine(164, 100, 28, C_BLUE);
  g.setTextColor(C_WHITE, C_BG);
  g.drawString("Total km", 6, 101);
  g.drawString("Ride km", 88, 101);
  g.drawString("Cardputer", 168, 101);

  invalidateAll();
}
void ClassicTheme::update(const WheelData& d) {
  int t = (int)lroundf(d.tempC);
  uint16_t bc = batColor(d.batteryPct);
  uint16_t tc = tempColor(t);
  int devBat = M5.Power.getBatteryLevel();
  icon.draw(devBat, batColor(devBat));
  fTitle.show(d.name, C_WHITE);
  
  fSpeed.show(String((int)lroundf(d.speedKmh)), C_WHITE);
  fKph.show("km/h", C_CYAN);
  fPwm.show("PWM", C_PURPLE);
  hPwm.draw(d.pwmPct / 100.0f, C_PURPLE);

  drawPercent(d.batteryPct, bc);
  vBat.draw(d.batteryPct / 100.0f, bc);

  drawTemp(t, tc);
  vTemp.draw((d.tempC - 20.0f) / 40.0f, tc);

  fTotal.show(String((int)d.totalKm), C_WHITE);
  fRide.show(String(d.tripKm, 1), C_WHITE);
  fCardBat.show(String(devBat) + "%", C_WHITE);
}
static String minSpeedLast = "";

void MinimalTheme::enter() {
  minSpeedLast = "";

  // Info line: FreeSansBold 12pt, centred under the speed
  fInfo = UiText{0, 100, 240, 20, 1, FREE_SANS_FONT_12, AL_CENTER};
  bBat  = UiHBar{8, 118, 224, 12};

  M5Cardputer.Display.fillScreen(C_BG);
  fInfo.invalidate();
  bBat.invalidate();
}

void MinimalTheme::update(const WheelData& d) {
  auto& g = M5Cardputer.Display;

  // Speed: FreeSansBold 24pt at its native size (no scaling)
  String s = String((int)lroundf(d.speedKmh));
  if (s != minSpeedLast) {
    g.fillRect(0, 4, 240, 88, C_BG);
    g.setFont(SEVEN_DIGIT_FONT);
    g.setTextSize(2);
    g.setTextColor(C_WHITE, C_BG);
    g.setTextDatum(MC_DATUM);
    g.drawString(s, 120, 50);
    minSpeedLast = s;
  }

  bBat.draw(d.batteryPct / 100.0f, batColor(d.batteryPct));

  String info = String(d.batteryPct) + "%  " +
                String((int)lroundf(d.tempC)) + "C  P" +
                String((int)lroundf(d.pwmPct)) + "%";
  fInfo.show(info, C_CYAN);
}
// ---------- registry ----------
static ClassicTheme classicTheme;
static MinimalTheme minimalTheme;

Theme* THEMES[] = { &classicTheme, &minimalTheme };
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);