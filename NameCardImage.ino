/*
  Vertical Stacked Name ID Card + Image - Glyph ESP32-S3 (ST7735 160x80 LCD)

  Letters are upright and stacked (A / N / I / S / H) and scroll up or down.
  You can also upload a picture/logo (WiFi web page) and show it:
      MODE 0 = name only
      MODE 1 = image only
      MODE 2 = image for a few seconds, then name scrolls once, repeat

  Change settings over:
    WiFi: join "NameCard" (pass 12345678) -> http://192.168.4.1
          (name, color, size, speed, brightness, direction, mode, IMAGE UPLOAD)
    BLE : connect to "NameCard", write text commands:
            TEXT:Your Name   COLOR:FF8800   SPEED:15   BRIGHT:80
            SIZE:5   DIR:0/1   MODE:0/1/2   IMGSEC:4
          (images can only be uploaded over WiFi)
  Buttons: TOP = pause/resume, CENTER = next color, BOTTOM = reverse direction

  Libraries: Adafruit GFX Library, Adafruit ST7735 and ST7789 Library
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

// ---------- Glyph pins (from your reference sketch) ----------
#define PIN_CS   21
#define PIN_DC   12
#define PIN_RST  42
#define PIN_MO   36
#define PIN_CLK  35
#define PIN_BLK  41
#define BTN_SW4  39   // bottom
#define BTN_SW5  38   // center
#define BTN_SW6  40   // top
// --------------------------------------------------------------

const char* AP_SSID = "NameCard";
const char* AP_PASS = "12345678";   // min 8 characters

#define CANVAS_ROTATION 0           // 0 = upright stacked letters

#define IMG_W 80
#define IMG_H 160
#define IMG_BYTES (IMG_W * IMG_H * 2)
#define IMG_FILE "/img.bin"

#define SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define CHAR_UUID    "6e400002-b5a3-f393-e0a9-e50e24dcca9e"

// Hardware SPI on your pins (fast). If the screen stays blank, replace with:
// Adafruit_ST7735 tft = Adafruit_ST7735(PIN_CS, PIN_DC, PIN_MO, PIN_CLK, PIN_RST);
Adafruit_ST7735 tft = Adafruit_ST7735(&SPI, PIN_CS, PIN_DC, PIN_RST);
GFXcanvas16* canvas;      // 80x160 off-screen buffer for the name
uint16_t* imgBuf = nullptr;
bool hasImage = false;

WebServer server(80);
Preferences prefs;
File upFile;

String   nameText = "ANISH";
uint32_t colorRGB = 0x00FF88;
int      speedMs  = 15;    // ms per 1px step (5 fast - 100 slow)
int      bright   = 80;    // backlight 1-100
int      textSize = 5;     // 1-7
int      dirFlag  = 0;     // 0 = scroll up, 1 = scroll down
int      mode     = 0;     // 0 name, 1 image, 2 image then name
int      imgSecs  = 4;     // seconds to show image in mode 2
bool     paused   = false;

enum Phase { PH_NAME, PH_IMG };
Phase phase = PH_NAME;
bool imgDrawn = false;
unsigned long phaseStart = 0;

int  posY = 160;
unsigned long lastStep = 0;
unsigned long lastBtn = 0;

const uint32_t presets[] = {0x00FF88, 0xFF0000, 0xFF8800, 0xFFFF00, 0x00AAFF, 0xFF00FF, 0xFFFFFF};
int presetIdx = 0;

// ---------- settings ----------
void saveSettings() {
  prefs.putString("text", nameText);
  prefs.putUInt("color", colorRGB);
  prefs.putInt("speed", speedMs);
  prefs.putInt("bright", bright);
  prefs.putInt("size", textSize);
  prefs.putInt("dir", dirFlag);
  prefs.putInt("mode", mode);
  prefs.putInt("imgsec", imgSecs);
}

void loadSettings() {
  nameText = prefs.getString("text", nameText);
  colorRGB = prefs.getUInt("color", colorRGB);
  speedMs  = prefs.getInt("speed", speedMs);
  bright   = prefs.getInt("bright", bright);
  textSize = prefs.getInt("size", textSize);
  dirFlag  = prefs.getInt("dir", dirFlag);
  mode     = prefs.getInt("mode", mode);
  imgSecs  = prefs.getInt("imgsec", imgSecs);
}

int charH() { return 8 * textSize + 2; }                 // one letter + 2px gap
int textLength() { return nameText.length() * charH(); }

void resetScroll() { posY = dirFlag ? -textLength() : canvas->height(); }

void setPhaseFromMode() {
  if (hasImage && mode >= 1) {
    phase = PH_IMG;
    imgDrawn = false;
    phaseStart = millis();
  } else {
    phase = PH_NAME;
  }
  resetScroll();
}

void applySettings() {
  analogWrite(PIN_BLK, map(constrain(bright, 1, 100), 1, 100, 10, 255));
  setPhaseFromMode();
}

void handleCommand(String cmd) {
  cmd.trim();
  int c = cmd.indexOf(':');
  if (c < 0) return;
  String key = cmd.substring(0, c);
  String val = cmd.substring(c + 1);
  key.toUpperCase();
  if (key == "TEXT" && val.length() > 0) nameText = val.substring(0, 40);
  else if (key == "COLOR") colorRGB = strtoul(val.c_str(), NULL, 16);
  else if (key == "SPEED") speedMs = constrain(val.toInt(), 5, 100);
  else if (key == "BRIGHT") bright = constrain(val.toInt(), 1, 100);
  else if (key == "SIZE") textSize = constrain(val.toInt(), 1, 7);
  else if (key == "DIR") dirFlag = val.toInt() ? 1 : 0;
  else if (key == "MODE") mode = constrain(val.toInt(), 0, 2);
  else if (key == "IMGSEC") imgSecs = constrain(val.toInt(), 1, 60);
  else return;
  saveSettings();
  applySettings();
}

// ---------- image storage ----------
bool loadImage() {
  File f = LittleFS.open(IMG_FILE, "r");
  if (!f) return false;
  if (f.size() != IMG_BYTES) { f.close(); return false; }
  size_t n = f.read((uint8_t*)imgBuf, IMG_BYTES);
  f.close();
  return n == IMG_BYTES;
}

void handleUploadChunk() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    upFile = LittleFS.open(IMG_FILE, "w");
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (upFile) upFile.write(u.buf, u.currentSize);
  } else if (u.status == UPLOAD_FILE_END) {
    if (upFile) upFile.close();
  }
}

void handleUploadDone() {
  hasImage = loadImage();
  if (hasImage) {
    if (mode == 0) mode = 2;          // show it automatically
    saveSettings();
    applySettings();
    server.send(200, "text/plain", "Image saved!");
  } else {
    LittleFS.remove(IMG_FILE);
    server.send(400, "text/plain", "Upload failed (wrong size).");
  }
}

void handleDelImg() {
  LittleFS.remove(IMG_FILE);
  hasImage = false;
  mode = 0;
  saveSettings();
  applySettings();
  server.sendHeader("Location", "/");
  server.send(303);
}

// ---------- web ----------
String htmlEscape(String s) {
  s.replace("&", "&amp;"); s.replace("<", "&lt;");
  s.replace(">", "&gt;");  s.replace("\"", "&quot;"); s.replace("'", "&#39;");
  return s;
}

String sel(int cur, int v) { return cur == v ? " selected" : ""; }

const char PAGE_SCRIPT[] PROGMEM = R"rawliteral(
<script>
const cv=document.getElementById('cv'),ctx=cv.getContext('2d');
let img=null;
function draw(){
  ctx.fillStyle='#000';ctx.fillRect(0,0,80,160);
  if(!img)return;
  const cover=document.getElementById('fit').value==='cover';
  const s=cover?Math.max(80/img.width,160/img.height):Math.min(80/img.width,160/img.height);
  const w=img.width*s,h=img.height*s;
  ctx.drawImage(img,(80-w)/2,(160-h)/2,w,h);
}
document.getElementById('f').onchange=function(e){
  const file=e.target.files[0];if(!file)return;
  const im=new Image();
  im.onload=function(){img=im;draw();};
  im.src=URL.createObjectURL(file);
};
document.getElementById('fit').onchange=draw;
function upload(){
  if(!img){alert('Choose an image first');return;}
  const d=ctx.getImageData(0,0,80,160).data;
  const b=new Uint8Array(80*160*2);
  for(let i=0;i<80*160;i++){
    const r=d[i*4],g=d[i*4+1],bl=d[i*4+2];
    const v=((bl&0xF8)<<8)|((g&0xFC)<<3)|(r>>3);
    b[i*2]=v&255;b[i*2+1]=v>>8;
  }
  const fd=new FormData();
  fd.append('img',new Blob([b]),'img.bin');
  fetch('/img',{method:'POST',body:fd}).then(r=>r.text()).then(t=>{alert(t);location.reload();})
    .catch(()=>alert('Upload failed'));
}
draw();
</script>
)rawliteral";

void handleRoot() {
  char hex[8];
  snprintf(hex, sizeof(hex), "#%06X", (unsigned)colorRGB);
  String p = "<!DOCTYPE html><html><head><meta name='viewport' "
    "content='width=device-width,initial-scale=1'><title>Name Card</title>"
    "<style>body{font-family:sans-serif;max-width:420px;margin:20px auto;padding:0 16px}"
    "input,select{width:100%;padding:10px;margin:6px 0 16px;box-sizing:border-box;font-size:16px}"
    "button{width:100%;padding:14px;font-size:18px;background:#0a7;color:#fff;border:0;border-radius:8px;margin-bottom:10px}"
    "button.red{background:#c33}canvas{border:1px solid #888;display:block;margin:0 auto 12px}"
    "hr{margin:24px 0}</style></head><body><h2>Name ID Card</h2><form action='/set'>"
    "<label>Name</label><input name='t' maxlength='40' value='" + htmlEscape(nameText) + "'>"
    "<label>Color</label><input type='color' name='c' value='" + String(hex) + "'>"
    "<label>Text size (1-7)</label><input type='range' name='z' min='1' max='7' value='" + String(textSize) + "'>"
    "<label>Speed (5 fast - 100 slow)</label><input type='range' name='s' min='5' max='100' value='" + String(speedMs) + "'>"
    "<label>Brightness</label><input type='range' name='b' min='1' max='100' value='" + String(bright) + "'>"
    "<label>Direction</label><select name='d'><option value='0'" + sel(dirFlag, 0) +
    ">Scroll up</option><option value='1'" + sel(dirFlag, 1) + ">Scroll down</option></select>"
    "<label>Display mode</label><select name='m'>"
    "<option value='0'" + sel(mode, 0) + ">Name only</option>"
    "<option value='1'" + sel(mode, 1) + ">Image only</option>"
    "<option value='2'" + sel(mode, 2) + ">Image, then name</option></select>"
    "<label>Image time in mode 3 (seconds)</label><input type='number' name='i' min='1' max='60' value='" + String(imgSecs) + "'>"
    "<button type='submit'>Update</button></form>"
    "<hr><h3>Image " + String(hasImage ? "(one is saved)" : "(none saved)") + "</h3>"
    "<input type='file' id='f' accept='image/*'>"
    "<label>Fit</label><select id='fit'><option value='contain'>Fit whole image</option>"
    "<option value='cover'>Crop to fill</option></select>"
    "<canvas id='cv' width='80' height='160'></canvas>"
    "<button type='button' onclick='upload()'>Upload image</button>"
    "<form action='/delimg'><button class='red' type='submit'>Delete image</button></form>";
  p += FPSTR(PAGE_SCRIPT);
  p += "</body></html>";
  server.send(200, "text/html", p);
}

void handleSet() {
  if (server.hasArg("t") && server.arg("t").length() > 0) nameText = server.arg("t").substring(0, 40);
  if (server.hasArg("c")) colorRGB = strtoul(server.arg("c").c_str() + 1, NULL, 16);
  if (server.hasArg("z")) textSize = constrain(server.arg("z").toInt(), 1, 7);
  if (server.hasArg("s")) speedMs = constrain(server.arg("s").toInt(), 5, 100);
  if (server.hasArg("b")) bright = constrain(server.arg("b").toInt(), 1, 100);
  if (server.hasArg("d")) dirFlag = server.arg("d").toInt() ? 1 : 0;
  if (server.hasArg("m")) mode = constrain(server.arg("m").toInt(), 0, 2);
  if (server.hasArg("i")) imgSecs = constrain(server.arg("i").toInt(), 1, 60);
  saveSettings();
  applySettings();
  server.sendHeader("Location", "/");
  server.send(303);
}

// ---------- BLE ----------
class CmdCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* ch) override {
    handleCommand(String(ch->getValue().c_str()));
  }
};

class SrvCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override {}
  void onDisconnect(BLEServer*) override { BLEDevice::startAdvertising(); }
};

void setupBLE() {
  BLEDevice::init("NameCard");
  BLEServer* srv = BLEDevice::createServer();
  srv->setCallbacks(new SrvCallbacks());
  BLEService* svc = srv->createService(SERVICE_UUID);
  BLECharacteristic* ch = svc->createCharacteristic(
    CHAR_UUID, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  ch->setCallbacks(new CmdCallbacks());
  svc->start();
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->start();
}

// ---------- drawing ----------
void render() {
  canvas->fillScreen(0);
  canvas->setTextSize(textSize);
  // Red and blue are swapped on this panel, so pass B,G,R
  canvas->setTextColor(tft.color565(colorRGB & 0xFF, (colorRGB >> 8) & 0xFF, (colorRGB >> 16) & 0xFF));
  int x = (canvas->width() - 5 * textSize) / 2;   // center horizontally
  for (unsigned i = 0; i < nameText.length(); i++) {
    int y = posY + i * charH();
    if (y > canvas->height() || y + 8 * textSize < 0) continue;
    canvas->setCursor(x, y);
    canvas->print(nameText[i]);
  }
  tft.drawRGBBitmap(0, 0, canvas->getBuffer(), 80, 160);
}

// returns true when the name has scrolled fully off and wrapped around
bool stepScroll() {
  if (dirFlag) {
    if (++posY > canvas->height()) { posY = -textLength(); return true; }
  } else {
    if (--posY < -textLength()) { posY = canvas->height(); return true; }
  }
  return false;
}

void handleButtons() {
  if (millis() - lastBtn < 250) return;
  if (digitalRead(BTN_SW6) == LOW) {          // top: pause/resume
    paused = !paused; lastBtn = millis();
  } else if (digitalRead(BTN_SW5) == LOW) {   // center: next color
    presetIdx = (presetIdx + 1) % (sizeof(presets) / sizeof(presets[0]));
    colorRGB = presets[presetIdx];
    saveSettings(); lastBtn = millis();
  } else if (digitalRead(BTN_SW4) == LOW) {   // bottom: reverse direction
    dirFlag = !dirFlag;
    saveSettings(); resetScroll(); lastBtn = millis();
  }
}

// ---------- main ----------
void setup() {
  Serial.begin(115200);
  prefs.begin("namecard", false);
  loadSettings();

  pinMode(PIN_BLK, OUTPUT);
  pinMode(BTN_SW4, INPUT_PULLUP);
  pinMode(BTN_SW5, INPUT_PULLUP);
  pinMode(BTN_SW6, INPUT_PULLUP);

  SPI.begin(PIN_CLK, -1, PIN_MO, PIN_CS);
  tft.initR(INITR_MINI160x80);
  tft.invertDisplay(false);
  tft.setSPISpeed(20000000);
  tft.setRotation(0);            // portrait 80x160
  tft.fillScreen(ST77XX_BLACK);

  canvas = new GFXcanvas16(80, 160);
  canvas->setRotation(CANVAS_ROTATION);
  canvas->setTextWrap(false);

  imgBuf = (uint16_t*)malloc(IMG_BYTES);
  if (LittleFS.begin(true) && imgBuf) hasImage = loadImage();

  applySettings();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.print("Web UI: http://");
  Serial.println(WiFi.softAPIP());
  server.on("/", handleRoot);
  server.on("/set", handleSet);
  server.on("/img", HTTP_POST, handleUploadDone, handleUploadChunk);
  server.on("/delimg", handleDelImg);
  server.begin();

  setupBLE();
}

void loop() {
  server.handleClient();
  handleButtons();
  if (paused) return;

  if (phase == PH_IMG) {
    if (!imgDrawn) {
      tft.drawRGBBitmap(0, 0, imgBuf, IMG_W, IMG_H);
      imgDrawn = true;
    }
    if (mode == 2 && millis() - phaseStart > (unsigned long)imgSecs * 1000UL) {
      phase = PH_NAME;
      resetScroll();
    }
    return;
  }

  if (millis() - lastStep >= (unsigned long)speedMs) {
    lastStep = millis();
    render();
    if (stepScroll() && mode == 2 && hasImage) {
      phase = PH_IMG;
      imgDrawn = false;
      phaseStart = millis();
    }
  }
}
