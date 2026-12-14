// AI Avatar Frame -> Room control (ESP32 + relay module)
//
// - Ghar ke Wi-Fi se apne aap judta hai, Wi-Fi jaane par khud dobara judta hai.
// - Network par naam: http://room.local  (ya Serial Monitor me dikha IP)
// - Phone ke browser me http://room.local kholo -> ON/OFF buttons (testing ke liye).
// - Avatar (Raspberry Pi) ke liye API:
//     GET /api/status                          -> sab devices ki halat (JSON)
//     GET /api/set?device=light1&state=on      -> state: on | off | toggle
//     GET /api/set?device=all&state=off        -> sab ek saath
//     GET /api/disco?state=on                  -> Light 1 disco (state: on | off), optional &minutes=5
//   API_KEY rakha ho to ?key=... ya header "X-Key" bhi bhejna hoga.
//
// - 2 taali (sound sensor) -> Light 1 ON/OFF.
// - OTA: fit hone ke baad naya code Wi-Fi se daalo (Arduino IDE -> Port -> "room at 192.168.x.x").
// - Watchdog: ESP32 kabhi atak jaaye to khud restart.
//
// Board: "ESP32 Dev Module" (ESP32-WROOM-32 DevKit). Sirf ESP32 core ki libraries chahiye.

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoOTA.h>
#include <esp_task_wdt.h>
#include "secrets.h"  // secrets.example.h ki copy -> secrets.h

#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""  // secrets.h me OTA_PASSWORD likhoge to Wi-Fi se code daalte waqt poochha jaayega
#endif

// ---------------- Settings (zaroorat ho to yahan badlo) ----------------
const char* HOSTNAME = "room";              // -> http://room.local
// Pakka IP: har baar yahi milega (router kuch bhi de). false = router jo de wahi.
const bool USE_STATIC_IP = true;
const IPAddress STATIC_IP(192, 168, 1, 200);  // -> http://192.168.1.200
const IPAddress GATEWAY(192, 168, 1, 1);      // router
const IPAddress SUBNET(255, 255, 255, 0);
const IPAddress DNS1(192, 168, 1, 1);
const IPAddress DNS2(8, 8, 8, 8);
const bool RELAY_ACTIVE_LOW = true;         // Zyada tar relay modules LOW par ON hote hain
const bool RESTORE_AFTER_POWER_CUT = true;  // Bijli jaane ke baad pehle wali halat wapas
const int STATUS_LED = 2;                   // DevKit ki neeli LED (Wi-Fi juda = jalti rahegi)
const bool USE_WALL_SWITCHES = true;        // Deewar ke switch ESP32 se jude hain (README section 3)
const unsigned long DEBOUNCE_MS = 60;       // Switch ki khatkhat ko ek hi baar gino

// Disco: Light 1 apne aap jalti-bujhti hai, 3 mode me, jo random badalte rehte hain.
const char* DISCO_DEVICE = "light1";
const unsigned long DISCO_DEFAULT_MIN = 5;  // Itne minute baad disco khud band (relay ki umar bachane ke liye)
const unsigned long DISCO_MAX_MIN = 30;

// Taali: sound sensor ka DO pin. 2 taali -> CLAP_DEVICE ulta (ON <-> OFF).
const bool USE_CLAP = true;
const int CLAP_PIN = 27;           // DO pin (CLAP_ANALOG = false ho tab)
const bool CLAP_ANALOG = true;     // true: AO pin padho, sensitivity phone page se (pech ki zaroorat nahi)
const int CLAP_AO_PIN = 34;        // AO pin. Sirf 32-39 (ADC1) chalenge, Wi-Fi ke saath ADC2 nahi chalta
const int CLAP_DEFAULT_THRESHOLD = 300;  // Kam = zyada sensitive. Phone page se badlo, yaad rehta hai
const char* CLAP_DEVICE = "light1";

struct Device {
  const char* id;    // API me yahi naam: light1, light2, fan, socket
  const char* name;  // Web page par dikhne wala naam
  uint8_t pin;       // Relay module ka IN pin kis GPIO se juda hai
  int8_t switchPin;  // Deewar ka switch kis GPIO se juda hai (-1 = koi switch nahi)
  bool on;
  // switch padhne ke liye (khud bhar jaate hain)
  bool swStable;
  bool swRaw;
  unsigned long swChangedAt;
};

// Relay: GPIO 23, 22, 21, 19.  Switch: GPIO 32, 33, 25, 26 (andar pull-up hai, boot par safe).
Device devices[] = {
  {"light1", "Light 1", 22, 32, false},  // Relay IN2 (light relay 1 se 2 par shift ki), switch 1
  {"light2", "Light 2", 23, 33, false},  // Relay IN1 (abhi khaali), switch 2
  {"fan",    "Fan",     21, 25, false},  // Relay IN3, switch 3
  {"socket", "Socket",  19, 26, false},  // Relay IN4, switch 4 (na ho to 26 ki jagah -1)
};
const size_t DEVICE_COUNT = sizeof(devices) / sizeof(devices[0]);
// -----------------------------------------------------------------------

WebServer server(80);
Preferences prefs;
bool wasConnected = false;
unsigned long lastWifiTry = 0;
unsigned long lastRelayClickAt = 0;  // relay ki "tak" ko taali na samjhe

void setupOta();  // neeche likha hai

void driveRelay(uint8_t pin, bool on) {
  bool level = on != RELAY_ACTIVE_LOW;  // active-low: ON -> LOW
  digitalWrite(pin, level ? HIGH : LOW);
  lastRelayClickAt = millis();
}

void applyRelay(const Device& d) { driveRelay(d.pin, d.on); }

Device* findDevice(const String& id) {
  for (size_t i = 0; i < DEVICE_COUNT; i++)
    if (id.equalsIgnoreCase(devices[i].id)) return &devices[i];
  return nullptr;
}

// ---------------- Disco ----------------
// Har mode ek chhota pattern hai: ON kitni der, OFF kitni der (ms), baar-baar chalta hai.
// Sabse tez 300 ms rakha hai: isse tez relay ke liye theek nahi.
struct DiscoMode {
  const char* name;
  const uint16_t* steps;  // ON, OFF, ON, OFF ...
  uint8_t count;
};
const uint16_t STEPS_SLOW[] = {1200, 1200};                         // aaram se
const uint16_t STEPS_FAST[] = {300, 300};                           // ekdum jaldi
const uint16_t STEPS_BEAT[] = {300, 300, 300, 300, 300, 1200, 900, 600};  // pattern: tak-tak-tak ... lamba
const DiscoMode DISCO_MODES[] = {
  {"slow", STEPS_SLOW, 2},
  {"fast", STEPS_FAST, 2},
  {"beat", STEPS_BEAT, 8},
};
const int DISCO_MODE_COUNT = 3;

struct {
  bool active = false;
  Device* dev = nullptr;
  int mode = 0;
  uint8_t step = 0;
  unsigned long stepAt = 0;
  unsigned long modeUntil = 0;
  unsigned long endAt = 0;
} disco;

void pickDiscoMode() {
  int next = random(DISCO_MODE_COUNT);
  if (next == disco.mode) next = (next + 1) % DISCO_MODE_COUNT;  // har baar naya mode
  disco.mode = next;
  disco.step = 0;
  disco.modeUntil = millis() + random(8000, 16000);  // 8-16 sec baad mode badlega
  Serial.printf("[disco] mode: %s\n", DISCO_MODES[disco.mode].name);
}

void stopDisco() {
  if (!disco.active) return;
  disco.active = false;
  applyRelay(*disco.dev);  // light wapas pehle jaisi (ON thi to ON, OFF thi to OFF)
  Serial.println("[disco] band");
}

void startDisco(Device& d, unsigned long minutes) {
  stopDisco();
  disco.active = true;
  disco.dev = &d;
  disco.mode = -1;
  disco.endAt = millis() + minutes * 60000UL;
  pickDiscoMode();
  disco.stepAt = millis();
  driveRelay(d.pin, true);  // step 0 = ON
  Serial.printf("[disco] shuru, %lu minute\n", minutes);
}

void runDisco() {
  if (!disco.active) return;
  unsigned long now = millis();
  if ((long)(now - disco.endAt) >= 0) {
    stopDisco();
    return;
  }
  const DiscoMode& m = DISCO_MODES[disco.mode];
  if (now - disco.stepAt < m.steps[disco.step]) return;
  disco.stepAt = now;
  disco.step = (disco.step + 1) % m.count;
  if (disco.step == 0 && (long)(now - disco.modeUntil) >= 0) pickDiscoMode();
  driveRelay(disco.dev->pin, disco.step % 2 == 0);  // even step = ON, odd = OFF
}

// Asli halat badlo. Disco chal raha ho to pehle use band karo.
void setDevice(Device& d, bool on) {
  if (disco.active && disco.dev == &d) stopDisco();
  if (d.on == on) return;
  d.on = on;
  applyRelay(d);
  if (RESTORE_AFTER_POWER_CUT) prefs.putBool(d.id, on);  // disco ki jhapak save nahi hoti (flash bachane ke liye)
  Serial.printf("[relay] %s -> %s\n", d.id, on ? "ON" : "OFF");
}

// ---------------- Taali (sound sensor) ----------------
// Sensor ka DO pin har tez awaaz par hilta hai. Ek "awaaz" = paas-paas ke jhatke.
// Taali chhoti hoti hai (<150 ms). Do taaliyan 0.2-0.9 sec ke fark par, phir 0.6 sec chup -> light ulti.
// Lambi awaaz (gaana, baat) ya 3+ jhatke -> kuch nahi.
volatile unsigned long soundEdgeAt = 0;
volatile bool soundEdge = false;
void IRAM_ATTR onSoundEdge() {
  soundEdgeAt = millis();
  soundEdge = true;
}

struct {
  bool inSound = false;
  unsigned long soundStart = 0, soundLast = 0;
  int claps = 0;
  unsigned long firstClap = 0, secondClap = 0;
} clap;

void onSoundEvent(unsigned long start, unsigned long length) {
  if (length > 150) {  // lambi awaaz = taali nahi
    clap.claps = 0;
    return;
  }
  if (clap.claps == 0) {
    clap.claps = 1;
    clap.firstClap = start;
  } else if (clap.claps == 1) {
    unsigned long gap = start - clap.firstClap;
    if (gap >= 200 && gap <= 900) {
      clap.claps = 2;
      clap.secondClap = start;
    } else {
      clap.firstClap = start;  // bahut jaldi/der se: isi ko pehli taali maano
    }
  } else {
    clap.claps = 0;  // teesri awaaz aa gayi -> ye 2 taali nahi thi
  }
}

// AO mode: mic ki awaaz ka level seedha padho. Shaant kamre ka level "base" hai;
// usse jitna upar-neeche jaaye wahi awaaz ki taaqat. Threshold se zyada = awaaz.
int clapThreshold = CLAP_DEFAULT_THRESHOLD;
float soundBase = 2048;
int soundPeakNow = 0, soundPeakLastSec = 0;
unsigned long soundPeakAt = 0;

void sampleSound() {
  int peak = 0;
  for (int i = 0; i < 40; i++) {  // ~1-2 ms ki awaaz
    int v = analogRead(CLAP_AO_PIN);
    soundBase += (v - soundBase) * 0.002f;
    int dev = abs(v - (int)soundBase);
    if (dev > peak) peak = dev;
  }
  if (peak > soundPeakNow) soundPeakNow = peak;
  if (millis() - soundPeakAt >= 1000) {  // phone page ke liye: pichhle 1 sec ki sabse tez awaaz
    soundPeakLastSec = soundPeakNow;
    soundPeakNow = 0;
    soundPeakAt = millis();
  }
  if (peak >= clapThreshold) {
    soundEdgeAt = millis();
    soundEdge = true;
  }
}

void setupClap() {
  if (!USE_CLAP) return;
  if (CLAP_ANALOG) {
    clapThreshold = prefs.getInt("clapth", CLAP_DEFAULT_THRESHOLD);
    analogReadResolution(12);
    analogSetPinAttenuation(CLAP_AO_PIN, ADC_11db);
    long sum = 0;
    for (int i = 0; i < 200; i++) sum += analogRead(CLAP_AO_PIN);
    soundBase = sum / 200.0f;
    Serial.printf("[clap] AO mode, base %d, threshold %d\n", (int)soundBase, clapThreshold);
  } else {
    pinMode(CLAP_PIN, INPUT);
    attachInterrupt(digitalPinToInterrupt(CLAP_PIN), onSoundEdge, CHANGE);
  }
}

void readClap() {
  if (!USE_CLAP) return;
  if (CLAP_ANALOG) sampleSound();
  unsigned long now = millis();
  if (soundEdge) {
    soundEdge = false;
    unsigned long at = soundEdgeAt;
    // Disco ke time ya relay ki "tak" ke 1.5 sec baad tak awaaz ko ansuna karo
    if (disco.active || now - lastRelayClickAt < 1500) {
      clap.claps = 0;
      clap.inSound = false;
      return;
    }
    if (!clap.inSound) {
      clap.inSound = true;
      clap.soundStart = at;
    }
    clap.soundLast = at;
  }
  if (clap.inSound && now - clap.soundLast > 60) {  // 60 ms chup = ek awaaz khatam
    clap.inSound = false;
    onSoundEvent(clap.soundStart, clap.soundLast - clap.soundStart);
  }
  if (clap.claps == 1 && now - clap.firstClap > 900) clap.claps = 0;
  if (clap.claps == 2 && !clap.inSound && now - clap.secondClap > 600) {
    clap.claps = 0;
    Device* d = findDevice(CLAP_DEVICE);
    if (d) {
      Serial.println("[clap] 2 taali!");
      setDevice(*d, !d->on);
    }
  }
}

// ---------------- Deewar ke switch ----------------
// Switch ka ek terminal GPIO par, doosra GND par. Switch ko kisi bhi taraf palto -> light ulti ho jaati hai
// (staircase switch jaisa). Isliye avatar se ON ki hui light switch se band ho sakti hai, aur ulta bhi.
void setupSwitches() {
  if (!USE_WALL_SWITCHES) return;
  for (size_t i = 0; i < DEVICE_COUNT; i++) {
    Device& d = devices[i];
    if (d.switchPin < 0) continue;
    pinMode(d.switchPin, INPUT_PULLUP);
    delay(5);
    d.swStable = d.swRaw = digitalRead(d.switchPin);  // shuru ki halat yaad, light nahi badlegi
    d.swChangedAt = millis();
  }
}

void readSwitches() {
  if (!USE_WALL_SWITCHES) return;
  unsigned long now = millis();
  for (size_t i = 0; i < DEVICE_COUNT; i++) {
    Device& d = devices[i];
    if (d.switchPin < 0) continue;
    bool raw = digitalRead(d.switchPin);
    if (raw != d.swRaw) {
      d.swRaw = raw;
      d.swChangedAt = now;
    } else if (raw != d.swStable && now - d.swChangedAt >= DEBOUNCE_MS) {
      d.swStable = raw;
      Serial.printf("[switch] %s palta\n", d.id);
      setDevice(d, !d.on);
    }
  }
}

// ---------------- HTTP ----------------
void sendJson(int code, const String& body) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", body);
}

void sendError(int code, const char* msg) {
  sendJson(code, String("{\"ok\":false,\"error\":\"") + msg + "\"}");
}

bool authorized() {
  if (strlen(API_KEY) == 0) return true;
  if (server.arg("key") == API_KEY) return true;
  if (server.header("X-Key") == API_KEY) return true;
  sendError(401, "wrong key");
  return false;
}

String statusJson() {
  String s = "{\"ok\":true,\"name\":\"";
  s += HOSTNAME;
  s += "\",\"ip\":\"" + WiFi.localIP().toString() + "\"";
  s += ",\"rssi\":" + String(WiFi.RSSI());
  s += ",\"uptime_s\":" + String(millis() / 1000);
  if (USE_CLAP && CLAP_ANALOG)
    s += ",\"clap\":{\"level\":" + String(soundPeakLastSec) + ",\"threshold\":" + String(clapThreshold) + "}";
  s += ",\"disco\":{\"on\":" + String(disco.active ? "true" : "false");
  if (disco.active) {
    s += ",\"device\":\"" + String(disco.dev->id) + "\",\"mode\":\"" + DISCO_MODES[disco.mode].name + "\"";
    s += ",\"left_s\":" + String((disco.endAt - millis()) / 1000);
  }
  s += "}";
  s += ",\"devices\":[";
  for (size_t i = 0; i < DEVICE_COUNT; i++) {
    if (i) s += ",";
    s += "{\"id\":\"" + String(devices[i].id) + "\",\"name\":\"" + devices[i].name +
         "\",\"on\":" + (devices[i].on ? "true" : "false") + "}";
  }
  s += "]}";
  return s;
}

void handleStatus() {
  if (!authorized()) return;
  sendJson(200, statusJson());
}

void handleSet() {
  if (!authorized()) return;
  String id = server.arg("device");
  String state = server.arg("state");
  state.toLowerCase();
  if (state != "on" && state != "off" && state != "toggle") {
    sendError(400, "state must be on, off or toggle");
    return;
  }
  if (id.equalsIgnoreCase("all")) {
    bool anyOn = false;
    for (size_t i = 0; i < DEVICE_COUNT; i++) anyOn |= devices[i].on;
    bool target = state == "on" || (state == "toggle" && !anyOn);
    for (size_t i = 0; i < DEVICE_COUNT; i++) setDevice(devices[i], target);
  } else {
    Device* d = findDevice(id);
    if (!d) {
      sendError(404, "unknown device");
      return;
    }
    setDevice(*d, state == "on" || (state == "toggle" && !d->on));
  }
  sendJson(200, statusJson());
}

const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Room</title>
<style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:20px;max-width:420px;margin:auto}
h1{font-size:22px}.row{display:flex;justify-content:space-between;align-items:center;background:#1e1e1e;
border-radius:12px;padding:14px 16px;margin:10px 0;font-size:18px}
button{font-size:16px;border:0;border-radius:10px;padding:10px 18px;min-width:80px;background:#333;color:#eee}
button.on{background:#f5b301;color:#111}#all,#disco{width:100%;margin-top:12px}
#disco.on{background:linear-gradient(90deg,#f0f,#0ff,#ff0);color:#111}#msg{color:#888;font-size:13px}
</style></head><body>
<h1>Room control</h1><div id="list"></div>
<button id="disco" onclick="disco()">Disco</button>
<button id="all" onclick="send('all','off')">Sab band karo</button>
<div id="clap" style="display:none;background:#1e1e1e;border-radius:12px;padding:14px 16px;margin-top:16px">
<div>Taali sensitivity</div>
<div style="font-size:13px;color:#aaa;margin:6px 0">Abhi ki awaaz: <b id="lvl">0</b> &nbsp; | &nbsp; Taali ke liye chahiye: <b id="thv">0</b></div>
<div style="height:10px;background:#333;border-radius:5px;overflow:hidden"><div id="bar" style="height:100%;width:0;background:#4caf50"></div></div>
<input id="th" type="range" min="20" max="2000" step="10" style="width:100%;margin-top:12px" onchange="setTh(this.value)" oninput="thv.textContent=this.value">
<div style="font-size:12px;color:#888;display:flex;justify-content:space-between"><span>&larr; zyada sensitive</span><span>kam sensitive &rarr;</span></div>
</div>
<p id="msg"></p>
<script>
const key=new URLSearchParams(location.search).get('key')||'';
const q=k=>key?'&key='+encodeURIComponent(key):'';
function draw(s){document.getElementById('list').innerHTML=s.devices.map(d=>
'<div class="row"><span>'+d.name+'</span><button class="'+(d.on?'on':'')+'" onclick="send(\''+d.id+'\',\'toggle\')">'+
(d.on?'ON':'OFF')+'</button></div>').join('');
const b=document.getElementById('disco');discoOn=s.disco.on;b.className=discoOn?'on':'';
b.textContent=discoOn?'Disco band karo ('+s.disco.mode+', '+Math.ceil(s.disco.left_s/60)+' min)':'Disco';
document.getElementById('msg').textContent='IP '+s.ip+' | Wi-Fi '+s.rssi+' dBm';
if(s.clap){const c=document.getElementById('clap');c.style.display='block';
document.getElementById('lvl').textContent=s.clap.level;
const bar=document.getElementById('bar');bar.style.width=Math.min(100,s.clap.level/20)+'%';
bar.style.background=s.clap.level>=s.clap.threshold?'#f5b301':'#4caf50';
const th=document.getElementById('th');if(document.activeElement!==th){th.value=s.clap.threshold;thv.textContent=s.clap.threshold;}}}
let discoOn=false;
function setTh(v){fetch('/api/clap?threshold='+v+q()).then(r=>r.json()).then(draw);}
function disco(){fetch('/api/disco?state='+(discoOn?'off':'on')+q()).then(r=>r.json()).then(draw);}
function send(id,st){fetch('/api/set?device='+id+'&state='+st+q()).then(r=>r.json()).then(draw);}
function load(){fetch('/api/status?'+q().slice(1)).then(r=>r.json()).then(draw).catch(()=>{});}
load();setInterval(load,1000);
</script></body></html>)HTML";

void handleDisco() {
  if (!authorized()) return;
  String state = server.arg("state");
  state.toLowerCase();
  String id = server.hasArg("device") ? server.arg("device") : String(DISCO_DEVICE);
  Device* d = findDevice(id);
  if (!d) {
    sendError(404, "unknown device");
    return;
  }
  if (state == "on") {
    unsigned long minutes = server.hasArg("minutes") ? server.arg("minutes").toInt() : DISCO_DEFAULT_MIN;
    if (minutes < 1) minutes = 1;
    if (minutes > DISCO_MAX_MIN) minutes = DISCO_MAX_MIN;
    startDisco(*d, minutes);
  } else if (state == "off") {
    stopDisco();
  } else {
    sendError(400, "state must be on or off");
    return;
  }
  sendJson(200, statusJson());
}

void handleClap() {
  if (!authorized()) return;
  if (server.hasArg("threshold")) {
    int t = server.arg("threshold").toInt();
    clapThreshold = constrain(t, 20, 3000);
    prefs.putInt("clapth", clapThreshold);
    Serial.printf("[clap] threshold %d\n", clapThreshold);
  }
  sendJson(200, statusJson());
}

void handleRoot() { server.send_P(200, "text/html", PAGE); }

// ---------------- Wi-Fi ----------------
void startWifi() {
  WiFi.setHostname(HOSTNAME);  // mode() se pehle, warna naam nahi lagta
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // command turant pahunche
  WiFi.setAutoReconnect(true);
  if (USE_STATIC_IP && !WiFi.config(STATIC_IP, GATEWAY, SUBNET, DNS1, DNS2))
    Serial.println("[wifi] pakka IP set nahi hua, router wala IP lega");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWifiTry = millis();
  Serial.printf("[wifi] '%s' se jud raha hoon...\n", WIFI_SSID);
}

void keepWifi() {
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !wasConnected) {
    Serial.printf("[wifi] juda! IP: %s  ->  http://%s.local\n", WiFi.localIP().toString().c_str(), HOSTNAME);
    MDNS.end();
    if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
    static bool otaStarted = false;
    if (!otaStarted) {
      setupOta();  // pehli baar Wi-Fi judne par
      otaStarted = true;
    } else {
      MDNS.enableArduino(3232, strlen(OTA_PASSWORD) > 0);  // dobara judne par IDE ko phir dikhe
    }
    digitalWrite(STATUS_LED, HIGH);
  }
  if (!connected) {
    digitalWrite(STATUS_LED, (millis() / 300) % 2);  // jhapakti LED = Wi-Fi nahi mila
    if (wasConnected) Serial.println("[wifi] Wi-Fi gaya, dobara koshish...");
    if (millis() - lastWifiTry > 15000) {  // 15 sec me nahi juda to phir se shuru
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      lastWifiTry = millis();
    }
  }
  wasConnected = connected;
}

// ---------------- OTA (Wi-Fi se naya code) ----------------
void setupOta() {
  ArduinoOTA.setHostname(HOSTNAME);
  if (strlen(OTA_PASSWORD) > 0) ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {
    stopDisco();
    Serial.println("[ota] naya code aa raha hai...");
  });
  ArduinoOTA.onProgress([](unsigned int, unsigned int) { esp_task_wdt_reset(); });
  ArduinoOTA.onEnd([]() { Serial.println("[ota] ho gaya, restart"); });
  ArduinoOTA.onError([](ota_error_t e) { Serial.printf("[ota] galti %u\n", e); });
  ArduinoOTA.begin();
}

// ---------------- Watchdog ----------------
void setupWatchdog() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = {.timeout_ms = 15000, .idle_core_mask = 0, .trigger_panic = true};
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
#else
  esp_task_wdt_init(15, true);
#endif
  esp_task_wdt_add(NULL);  // loop 15 sec tak atka -> restart
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n[room] shuru");

  prefs.begin("room", false);
  for (size_t i = 0; i < DEVICE_COUNT; i++) {
    Device& d = devices[i];
    d.on = RESTORE_AFTER_POWER_CUT ? prefs.getBool(d.id, false) : false;
    pinMode(d.pin, OUTPUT);
    applyRelay(d);  // turant sahi level, taaki relay bekaar me na khatke
  }
  pinMode(STATUS_LED, OUTPUT);
  setupSwitches();
  setupClap();

  startWifi();

  const char* headers[] = {"X-Key"};
  server.collectHeaders(headers, 1);
  server.on("/", handleRoot);
  server.on("/api/status", handleStatus);
  server.on("/api/set", handleSet);
  server.on("/api/disco", handleDisco);
  server.on("/api/clap", handleClap);
  server.onNotFound([]() { sendError(404, "not found"); });
  server.begin();
  setupWatchdog();
}

void loop() {
  esp_task_wdt_reset();
  keepWifi();
  readSwitches();  // Wi-Fi na ho tab bhi switch chalte rahenge
  readClap();
  runDisco();
  if (WiFi.status() == WL_CONNECTED) ArduinoOTA.handle();
  server.handleClient();
  delay(2);
}
