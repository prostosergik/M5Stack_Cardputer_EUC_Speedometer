// Themes.h: declarations for the EUC display.
// Definitions are in Themes.cpp.
#pragma once
#include <M5Cardputer.h>

// ---------- data contract: the sketch fills this, every theme reads it ----------
struct WheelData {
  float speedKmh     = 0;   // km/h
  float pwmPct       = 0;   // 0..100
  int   batteryPct   = 0;   // wheel battery, 0..100
  float tempC        = 0;   // motor temperature, C
  float totalKm      = 0;
  float tripKm       = 0;
  String name        = "EUC";       // wheel name, shown in the title
};

// ---------- colours ----------
extern const uint16_t C_BG, C_BLUE, C_CYAN, C_WHITE, C_DIM;
extern const uint16_t C_GREEN, C_ORANGE, C_PURPLE, C_RED;
extern const uint16_t C_LIME, C_BAT_ORANGE, C_REDISH;

// ---------- colour rules ----------
uint16_t batColor(int p);
uint16_t tempColor(int c);

// ---------- widgets ----------
enum Align { AL_LEFT, AL_CENTER, AL_RIGHT };

// Text: repaints only when its string or colour changes.
struct UiText {
  int x, y, w, h;
  uint8_t size;
  const lgfx::IFont* font;
  Align align;
  String last;
  uint16_t lastCol = 0;
  bool drawn = false;
  bool scaleFont = false;   // smooth fonts: apply size as a multiplier

  void invalidate();
  bool show(const String& s, uint16_t col);   // returns true if it painted
};

// Vertical bar, fills bottom to top.
struct UiVBar {
  int x, y, w, h;
  int lit = 0;
  uint16_t color = 0;
  bool drawn = false;

  void invalidate();
  void draw(float frac, uint16_t col);
};

// Horizontal bar, fills left to right.
struct UiHBar {
  int x, y, w, h;
  int lit = 0;
  uint16_t color = 0;
  bool drawn = false;

  void invalidate();
  void draw(float frac, uint16_t col);
};

// Small battery icon, top right.
struct UiBatIcon {
  int last = -1;
  uint16_t lastCol = 0;

  void invalidate();
  void draw(int lvl, uint16_t col);
};

// ---------- theme base ----------
class Theme {
public:
  virtual ~Theme() {}
  virtual const char* name() const = 0;
  virtual void enter() = 0;                     // clear and draw static parts
  virtual void update(const WheelData& d) = 0;  // called every frame
};

// ---------- themes ----------
class ClassicTheme : public Theme {
  UiText fTitle, fTotal, fRide, fCardBat;
  UiText fSpeed, fKph, fPwm;
  UiText fTemp, fBat;
  UiVBar vTemp, vBat;
  UiHBar hPwm;
  UiBatIcon icon;

  void invalidateAll();
  void drawTemp(int c, uint16_t col);
  void drawPercent(int p, uint16_t col);

public:
  const char* name() const override { return "Classic"; }
  void enter() override;
  void update(const WheelData& d) override;
};

class MinimalTheme : public Theme {
  UiText fSpeed, fInfo;
  UiHBar bBat;

public:
  const char* name() const override { return "Minimal"; }
  void enter() override;
  void update(const WheelData& d) override;
};

// ---------- registry ----------
extern Theme* THEMES[];
extern const int THEME_COUNT;