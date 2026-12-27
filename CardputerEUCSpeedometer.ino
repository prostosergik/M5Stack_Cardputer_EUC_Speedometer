// EUC display with swappable themes, driven by a real wheel over BLE.
// Start-up shows nearby Bluetooth wheels. Pick one with Enter,
// then the active theme draws the live data.
//
// Keys, device list:   ; .  move     Enter  connect     R  rescan
// Keys, theme screen:  N    next theme     D  disconnect, back to list
//
// Serial Monitor (115200) prints every new device with its raw name bytes.

#include <M5Cardputer.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "Themes.h"

namespace {

// ---------- BLE ----------
BLEUUID SERVICE_UUID("0000ffe0-0000-1000-8000-00805f9b34fb");
BLEUUID CHAR_UUID("0000ffe1-0000-1000-8000-00805f9b34fb");
BLEClient* client = nullptr;
String wheelName = "";          // name of the wheel we are connected to

// ---------- calibration ----------
const float SPEED_SCALE = 0.036f;   // km/h per raw unit (WheelLog: raw*3.6 in 0.01 km/h)
const float ROT_SPEED = 50.0f, ROT_VOLT = 84.0f, POWER_F = 0.90f;   // AppConfig defaults

// ---------- PWM alarm ----------
const float ALARM_PWM_VALUE = 80.0f;   // percent. Beep when estimated PWM is at or above this
const uint8_t BEEP_VOLUME = 255;        // 0-255
const uint16_t BEEP_FREQ_HZ = 2000;
const uint16_t BEEP_LEN_MS = 40;
const unsigned long BEEP_INTERVAL_MS = 200;

// ---------- frame reassembly ----------
uint8_t frame[24];
int fillCount = -1;
uint8_t prevByte = 0;

// ---------- decoded values ----------
volatile int speedRaw = 0, voltageRaw = 0, distanceRaw = 0;
volatile int tempCentiC = 0, batteryPct = 0;
volatile uint32_t totalDistance = 0;   // metres

uint16_t lastTripRaw = 0;
uint32_t tripWraps = 0;
bool tripSeen = false;

void updateTrip(uint16_t raw) {
  if (!tripSeen) { lastTripRaw = raw; tripSeen = true; return; }
  if (raw < lastTripRaw && (lastTripRaw - raw) > 32768) tripWraps++;
  lastTripRaw = raw;
}

float tripKm() {
  return (tripWraps * 65536.0f + lastTripRaw) / 1000.1f;
}

float estimatedPwmPct() {
  float kmh = fabsf(speedRaw * SPEED_SCALE);
  float volts = voltageRaw / 100.0f;
  float denom = (ROT_SPEED / ROT_VOLT) * volts * POWER_F;
  if (denom <= 0) return 0.0f;
  return kmh / denom * 100.0f;
}

// Repeats a short quiet beep while estimated PWM is over ALARM_PWM_VALUE.
void updateAlarmBeep() {
  static unsigned long lastBeep = 0;

  if (estimatedPwmPct() < ALARM_PWM_VALUE) return;

  unsigned long now = millis();
  if (now - lastBeep < BEEP_INTERVAL_MS) return;
  lastBeep = now;

  M5Cardputer.Speaker.setVolume(BEEP_VOLUME);
  M5Cardputer.Speaker.tone(BEEP_FREQ_HZ, BEEP_LEN_MS);
}

void decodeLive() {
  voltageRaw   = (frame[2] << 8) | frame[3];
  speedRaw     = (int16_t)((frame[4] << 8) | frame[5]);
  distanceRaw  = (frame[8] << 8) | frame[9];
  updateTrip((uint16_t)distanceRaw);
  int t        = (int16_t)((frame[12] << 8) | frame[13]);
  tempCentiC   = (int)lroundf(((t / 340.0f) + 36.53f) * 100.0f);

  if (voltageRaw <= 5290)      batteryPct = 0;
  else if (voltageRaw >= 6580) batteryPct = 100;
  else                         batteryPct = (voltageRaw - 5290) / 13;
}

void decodeSettings() {
  totalDistance = ((uint32_t)frame[2] << 24) | ((uint32_t)frame[3] << 16) |
                  ((uint32_t)frame[4] << 8)  | frame[5];
}

void processFrame() {
  if (frame[20] != 0x5A || frame[21] != 0x5A ||
      frame[22] != 0x5A || frame[23] != 0x5A) return;
  switch (frame[18]) {
    case 0x00: decodeLive();     break;
    case 0x04: decodeSettings(); break;
    default: break;
  }
}

void feedByte(uint8_t c) {
  if (fillCount < 0) {
    if (prevByte == 0x55 && c == 0xAA) {
      frame[0] = 0x55; frame[1] = 0xAA;
      fillCount = 2;
    }
    prevByte = c;
    return;
  }
  frame[fillCount++] = c;
  if (fillCount == 24) {
    processFrame();
    fillCount = -1;
    prevByte = 0;
  }
}

void onNotify(BLERemoteCharacteristic* ch, uint8_t* data, size_t len, bool isNotify) {
  for (size_t i = 0; i < len; i++) feedByte(data[i]);
}

// The only place that connects wheel telemetry to the theme's data contract.
WheelData readWheel() {
  WheelData w;
  w.name       = wheelName.substring(0, 12);   // title width fits about 12 characters
  w.speedKmh   = speedRaw * SPEED_SCALE;
  w.pwmPct     = estimatedPwmPct();
  w.batteryPct = batteryPct;
  w.tempC      = tempCentiC / 100.0f;
  w.totalKm    = totalDistance / 1000.0f;
  w.tripKm     = tripKm();
  return w;
}

// ---------- shared look (same header as ClassicTheme) ----------
const lgfx::GFXfont* UI_FONT = &lgfx::fonts::FreeSansBold9pt7b;

void drawHeader() {
  auto& d = M5Cardputer.Display;
  d.drawCircle(16, 10, 8, C_BLUE);
  d.drawCircle(16, 10, 5, C_BLUE);
  d.drawFastHLine(3, 20, 234, C_BLUE);
}

// ---------- status screen (connecting / failed) ----------
String statusShown = "";

void showStatus(const String& line1, const String& line2) {
  String key = line1 + "|" + line2;
  if (key == statusShown) return;
  statusShown = key;

  auto& d = M5Cardputer.Display;
  d.fillScreen(C_BG);
  drawHeader();
  d.setFont(UI_FONT);
  d.setTextSize(1);
  d.setTextDatum(TC_DATUM);
  d.setTextColor(C_WHITE, C_BG);
  d.drawString(line1, 120, 52);
  d.setTextColor(C_CYAN, C_BG);
  d.drawString(line2, 120, 84);
}

// ---------- screen mode ----------
enum Mode { PICK, LIVE };
Mode mode = PICK;

// ---------- theme switching ----------
int themeIndex = 0;
bool themeShown = false;   // true once the active theme has drawn its static parts

void enterTheme() {
  statusShown = "";
  THEMES[themeIndex]->enter();
  themeShown = true;
}

void switchTheme(int i) {
  themeIndex = ((i % THEME_COUNT) + THEME_COUNT) % THEME_COUNT;
  themeShown = false;      // loop() redraws it while a wheel is live
}

// ---------- device table ----------
// Filled by scan callbacks on the BLE task. Everything else runs in loop().
// listLock guards every access to table[] and tableCount.
//
// Rules:
//  - A device is shown only after MIN_HITS advertisements (filters one-off noise).
//  - It stays for DEVICE_TIMEOUT_MS after its last advertisement (ignores gaps).
//  - Rows are one per name; if a name arrives under a new address, the newest wins.
//  - Rows keep first-seen order, so nothing reshuffles while you watch.
//  - The cursor follows the selected name, not the row number.
struct Entry {
  String addr;
  String name;
  int rssi;
  unsigned long lastSeen;
  uint16_t hits;
};
const int MAX_ENTRIES = 24;
const uint16_t MIN_HITS = 2;
const unsigned long DEVICE_TIMEOUT_MS = 15000;
Entry table[MAX_ENTRIES];
volatile int tableCount = 0;

SemaphoreHandle_t listLock = nullptr;
volatile bool listDirty = true;
volatile bool scanRunning = false;

// Row cache. Rebuilt only by loop(), so only loop() reads or writes it.
int rowIdx[MAX_ENTRIES];
int rowCount = 0;
int sel = 0;
String selName = "";

// Keeps letters, digits, '_', '-' and space. Everything else is dropped.
bool isNameChar(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ';
}

String cleanName(const String& raw) {
  String out = "";
  for (unsigned i = 0; i < raw.length(); i++) {
    char c = raw.charAt(i);
    if (isNameChar(c)) out += c;
  }
  out.trim();
  return out;
}

// Last four hex digits of an address, used to label unnamed wheels.
String shortAddr(const String& addr) {
  String hex = "";
  for (unsigned i = 0; i < addr.length(); i++) {
    char c = addr.charAt(i);
    if (isxdigit((unsigned char)c)) hex += c;
  }
  return hex.substring(hex.length() - 4);
}

// Reads the device name from the advertisement's AD structures. Each structure
// is [length][type][data...], where length counts the type byte and the data.
// Only type 0x09 (complete name) or 0x08 (shortened name) is used, and exactly
// length-1 bytes are read, so the name cannot run into the bytes after it.
String nameFromPayload(BLEAdvertisedDevice& dev) {
  const uint8_t* p = dev.getPayload();
  size_t total = dev.getPayloadLength();
  String shortName = "";
  String fullName = "";

  size_t i = 0;
  while (i < total) {
    uint8_t len = p[i];
    if (len == 0) break;                    // padding, end of structures
    if (i + len >= total) break;            // structure runs past the payload
    uint8_t type = p[i + 1];

    if (type == 0x09 || type == 0x08) {
      String s = "";
      for (uint8_t k = 2; k <= len; k++) s += (char)p[i + k];
      if (type == 0x09) fullName = s;
      else              shortName = s;
    }
    i += len + 1;
  }

  String name = fullName.length() > 0 ? fullName : shortName;
  return cleanName(name);
}

// Caller must hold listLock.
int findEntry(const String& addr) {
  for (int i = 0; i < tableCount; i++) {
    if (table[i].addr == addr) return i;
  }
  return -1;
}

class ListCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    String addr = String(dev.getAddress().toString().c_str());
    bool isWheel = dev.isAdvertisingService(SERVICE_UUID);
    String name = nameFromPayload(dev);

    // Show named devices, and unnamed devices that advertise the wheel service.
    if (name.length() == 0 && !isWheel) return;
    if (name.length() == 0) name = "Unnamed " + shortAddr(addr);

    int rssi = dev.getRSSI();
    unsigned long now = millis();

    xSemaphoreTake(listLock, portMAX_DELAY);
    int idx = findEntry(addr);
    bool isNew = false;
    if (idx < 0 && tableCount < MAX_ENTRIES) {
      idx = tableCount;
      table[idx].addr = addr;
      table[idx].hits = 0;
      tableCount = tableCount + 1;
      isNew = true;
    }
    if (idx >= 0) {
      table[idx].name = name;
      table[idx].rssi = rssi;
      table[idx].lastSeen = now;
      if (table[idx].hits < 65535) table[idx].hits++;
      listDirty = true;
    }
    xSemaphoreGive(listLock);

    // if (isNew) {
    //   Serial.printf("NEW %s rssi=%d wheelService=%d name=\"%s\" payload=",
    //                 addr.c_str(), rssi, isWheel ? 1 : 0, name.c_str());
    //   const uint8_t* p = dev.getPayload();
    //   for (size_t i = 0; i < dev.getPayloadLength(); i++) {
    //     Serial.printf("%02X ", p[i]);
    //   }
    //   Serial.println();
    // }
  }
};

ListCallbacks listCb;

// Removes devices not seen for DEVICE_TIMEOUT_MS. Keeps first-seen order.
void pruneTable() {
  unsigned long now = millis();
  xSemaphoreTake(listLock, portMAX_DELAY);
  int keep = 0;
  for (int i = 0; i < tableCount; i++) {
    if (now - table[i].lastSeen <= DEVICE_TIMEOUT_MS) {
      if (i != keep) table[keep] = table[i];
      keep++;
    }
  }
  if (keep != tableCount) {
    tableCount = keep;
    listDirty = true;
  }
  xSemaphoreGive(listLock);
}

// Rebuilds the visible rows from the table and keeps the cursor on the same name.
void refreshRows() {
  xSemaphoreTake(listLock, portMAX_DELAY);

  int n = 0;
  for (int i = 0; i < tableCount; i++) {
    if (table[i].hits < MIN_HITS) continue;

    int dup = -1;
    for (int j = 0; j < n; j++) {
      if (table[rowIdx[j]].name == table[i].name) { dup = j; break; }
    }
    if (dup < 0) {
      rowIdx[n++] = i;
    } else if (table[i].lastSeen > table[rowIdx[dup]].lastSeen) {
      rowIdx[dup] = i;   // same name, newer address
    }
  }
  rowCount = n;

  if (selName.length() > 0) {
    for (int j = 0; j < rowCount; j++) {
      if (table[rowIdx[j]].name == selName) { sel = j; break; }
    }
  }
  if (sel >= rowCount) sel = (rowCount > 0) ? rowCount - 1 : 0;
  if (rowCount > 0) selName = table[rowIdx[sel]].name;

  xSemaphoreGive(listLock);
}

void onScanDone(BLEScanResults results) {
  scanRunning = false;
}

// Non-blocking: the scan runs in the background and onScanDone fires when it ends.
void startScan() {
  BLEScan* scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(&listCb, false);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  scanRunning = true;
  scan->start(4, onScanDone, false);
}

void stopScan() {
  BLEDevice::getScan()->stop();
}

void setSelection(int j) {
  if (j < 0 || j >= rowCount) return;
  sel = j;
  xSemaphoreTake(listLock, portMAX_DELAY);
  selName = table[rowIdx[j]].name;
  xSemaphoreGive(listLock);
  listDirty = true;
}

const int ROW_Y0 = 26, ROW_H = 20, VISIBLE_ROWS = 5;

void drawList() {
  auto& d = M5Cardputer.Display;

  if (rowCount == 0) {
    d.fillRect(0, ROW_Y0, 240, ROW_H * VISIBLE_ROWS, C_BG);
    d.setFont(UI_FONT);
    d.setTextSize(1);
    d.setTextDatum(TL_DATUM);
    d.setTextColor(C_CYAN, C_BG);
    d.drawString("Searching...", 8, ROW_Y0 + 2);
    return;
  }

  int top = (sel >= VISIBLE_ROWS) ? sel - VISIBLE_ROWS + 1 : 0;

  // Pass 1: every row background. Pass 2: the text. Text is never painted over
  // by a neighbouring row's background, so descenders like '_' stay visible.
  for (int row = 0; row < VISIBLE_ROWS; row++) {
    int j = top + row;
    int y = ROW_Y0 + row * ROW_H;
    bool on = (j == sel && j < rowCount);
    d.fillRect(0, y, 240, ROW_H, on ? C_DIM : C_BG);
  }

  for (int row = 0; row < VISIBLE_ROWS; row++) {
    int j = top + row;
    int y = ROW_Y0 + row * ROW_H;
    bool on = (j == sel && j < rowCount);
    uint16_t bg = on ? C_DIM : C_BG;

    if (j >= rowCount) continue;

    xSemaphoreTake(listLock, portMAX_DELAY);
    String name = table[rowIdx[j]].name;
    int rssi = table[rowIdx[j]].rssi;
    xSemaphoreGive(listLock);

    if (on) d.fillRect(0, y, 3, ROW_H, C_BLUE);   // selection marker, like the theme bars

    d.setFont(UI_FONT);
    d.setTextSize(1);
    d.setTextDatum(TL_DATUM);
    d.setTextColor(on ? C_WHITE : C_CYAN, bg);
    d.drawString(name.substring(0, 16), 8, y + 3);

    d.setFont(nullptr);
    d.setTextSize(1);
    d.setTextDatum(TR_DATUM);
    d.setTextColor(C_CYAN, bg);
    d.drawString(String(rssi) + " dBm", 234, y + 6);
  }
}

void enterPick() {
  statusShown = "";
  auto& d = M5Cardputer.Display;
  d.fillScreen(C_BG);
  drawHeader();
  listDirty = true;
  mode = PICK;
}

// ---------- BLE connection ----------
bool connected() {
  return client != nullptr && client->isConnected();
}

bool connectTo(const String& addr) {
  if (!client->connect(BLEAddress(addr.c_str()))) return false;

  BLERemoteService* service = client->getService(SERVICE_UUID);
  if (service == nullptr) { client->disconnect(); return false; }

  BLERemoteCharacteristic* ch = service->getCharacteristic(CHAR_UUID);
  if (ch == nullptr || !ch->canNotify()) { client->disconnect(); return false; }

  fillCount = -1;
  prevByte = 0;
  ch->registerForNotify(onNotify);   // subscribe only, no writes
  return true;
}

void connectSelected() {
  String addr = "", name = "";
  xSemaphoreTake(listLock, portMAX_DELAY);
  if (sel < rowCount) {
    addr = table[rowIdx[sel]].addr;
    name = table[rowIdx[sel]].name;
  }
  xSemaphoreGive(listLock);
  if (addr.length() == 0) return;

  stopScan();
  delay(200);                        // let the radio settle before connecting
  showStatus("connecting", name);

  if (connectTo(addr)) {
    wheelName = name;
    mode = LIVE;
    themeShown = false;
  } else {
    showStatus("connect failed", name);
    delay(2000);
    enterPick();
  }
}

// ---------- keyboard (polled, each held key fires once) ----------
struct KeyPress {
  bool up = false, down = false, enter = false;
  bool rescan = false, next = false, disconnect = false;
};

String prevKeys = "";
bool prevEnter = false;

KeyPress pollKeys() {
  KeyPress k;
  if (!M5Cardputer.Keyboard.isPressed()) {
    prevKeys = "";
    prevEnter = false;
    return k;
  }

  auto st = M5Cardputer.Keyboard.keysState();
  String cur = "";
  for (auto c : st.word) cur += c;

  for (unsigned i = 0; i < cur.length(); i++) {
    char c = cur.charAt(i);
    if (prevKeys.indexOf(c) >= 0) continue;

    char key = (c >= 'A' && c <= 'Z') ? c + 32 : c;
    switch (key) {
      case ';': k.up = true;         break;
      case '.': k.down = true;       break;
      case 'r': k.rescan = true;     break;
      case 'n': k.next = true;       break;
      case 'd': k.disconnect = true; break;
    }
  }

  if (st.enter && !prevEnter) k.enter = true;
  prevEnter = st.enter;
  prevKeys = cur;
  return k;
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(1);
  Serial.begin(115200);
  delay(1500);

  listLock = xSemaphoreCreateMutex();
  BLEDevice::init("");
  client = BLEDevice::createClient();
  enterPick();
}

void loop() {
  M5Cardputer.update();
  KeyPress k = pollKeys();

  if (mode == PICK) {
    static unsigned long lastMaint = 0;
    if (millis() - lastMaint >= 300) {
      lastMaint = millis();
      pruneTable();
      refreshRows();
    }

    if (k.up)   setSelection(sel - 1);
    if (k.down) setSelection(sel + 1);

    if (k.rescan) {
      xSemaphoreTake(listLock, portMAX_DELAY);
      tableCount = 0;
      xSemaphoreGive(listLock);
      rowCount = 0;
      sel = 0;
      selName = "";
      listDirty = true;
    }

    if (k.enter && rowCount > 0) { connectSelected(); return; }

    if (!scanRunning) startScan();

    static unsigned long lastListDraw = 0;
    if (listDirty && millis() - lastListDraw >= 300) {
      lastListDraw = millis();
      listDirty = false;
      drawList();
    }
    delay(10);
    return;
  }

  // LIVE: a wheel is connected and its data is on screen
  if (!connected()) {
    enterPick();
    return;
  }
  if (k.disconnect) {
    client->disconnect();
    enterPick();
    return;
  }
  if (k.next) switchTheme(themeIndex + 1);
  if (!themeShown) enterTheme();

  static unsigned long lastDraw = 0;
  if (millis() - lastDraw >= 200) {
    lastDraw = millis();
    THEMES[themeIndex]->update(readWheel());
    updateAlarmBeep();
  }
  delay(10);
}
