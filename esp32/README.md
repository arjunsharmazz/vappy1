# ESP32 Room Control: saaman, wiring, code

ESP32 ghar ke Wi-Fi se juda rehta hai. Avatar frame (Raspberry Pi) usse Wi-Fi par command bhejta hai, aur
ESP32 relay ke zariye light/pankha ON-OFF karta hai. Internet ki zaroorat nahi, sirf ghar ka Wi-Fi chahiye.

> ⚠️ **220 V jaanleva hai.** Wiring hamesha **MCB band karke** karo, aur tester se check karo ki line me current nahi hai.
> ESP32 aur relay ke beech ki low-voltage wiring khud kar sakte ho; switch board wali 220 V wiring par shak ho to electrician se karwao.

## 1. Saaman ki list

| # | Cheez | Kitna | Andaaz ki keemat | Dhyan rakho |
|---|---|---|---|---|
| 1 | **ESP32 DevKit V1** (ESP32-WROOM-32, 30 ya 38 pin) | 1 | ₹350–450 | USB **data** cable bhi chahiye (sirf charging wali nahi) |
| 2 | **4-channel 5 V relay module, optocoupler wala** | 1 | ₹180–250 | Board par **JD-VCC jumper** ho, relay par **10A 250VAC** likha ho |
| 3 | **5 V power**: purana mobile charger (5 V, 1 A ya zyada) + USB cable | 1 | ₹0–150 | Sabse safe tareeka. Ya **Hi-Link HLK-5M05** (220 V → 5 V) module, ₹150 |
| 4 | Female-to-female **jumper wires** | 10 | ₹50 | ESP32 → relay ke liye |
| 5 | **Wire 1 mm²** (ya 1.5 mm²) laal + kaala | 2–3 m | ₹60 | 220 V wiring ke liye. Patli wire mat lagao |
| 6 | **Plastic box / modular board ke peeche ki jagah** | 1 | ₹100–200 | ESP32 + relay band rahein, haath na lage |
| 7 | **Fuse holder + 2A fuse** (Hi-Link use karo to) | 1 | ₹40 | Hi-Link ke 220 V input par |
| 8 | Insulation tape, chhota screwdriver, **line tester** | – | – | Multimeter ho to aur achha |

Ek channel = ek cheez. 4-channel me: Light 1, Light 2, Fan, aur ek spare (socket/night lamp).
Aur chahiye to 8-channel module le lo; code me bas list badhani hai.

## 2. Low-voltage wiring (ESP32 ↔ relay module)

Relay module ke paas do taraf pins hain:
- **Ek taraf**: `GND  IN1  IN2  IN3  IN4  VCC`
- **Doosri taraf ek jumper**: `JD-VCC  VCC  GND`

**Pehle JD-VCC wala jumper (topi) nikaal do.** Isse relay ki coil ko 5 V milega aur ESP32 ko 3.3 V signal.
Jumper laga rehne par 3.3 V ESP32 se relay theek se OFF nahi hota.

```
   ESP32 DevKit                       4-Channel Relay Module
  ┌──────────────┐                  ┌─────────────────────────┐
  │          3V3 ├──────────────────┤ VCC   (IN wali line)    │
  │          GND ├──────────┬───────┤ GND   (IN wali line)    │
  │      GPIO 23 ├──────────┼───────┤ IN1  → Light 1          │
  │      GPIO 22 ├──────────┼───────┤ IN2  → Light 2          │
  │      GPIO 21 ├──────────┼───────┤ IN3  → Fan              │
  │      GPIO 19 ├──────────┼───────┤ IN4  → Spare            │
  │              │          │       │                         │
  │   VIN (5 V)  ├──────────┼───────┤ JD-VCC  (jumper hatao!) │
  │              │          └───────┤ GND  (jumper wali line) │
  └──────┬───────┘                  └─────────────────────────┘
         │ USB
   5 V mobile charger
```

| ESP32 pin | Relay module pin |
|---|---|
| 3V3 | VCC (IN wali line) |
| GND | GND (IN wali line) **aur** GND (JD-VCC wali line) |
| VIN / 5V | JD-VCC |
| GPIO 23 | IN1 |
| GPIO 22 | IN2 |
| GPIO 21 | IN3 |
| GPIO 19 | IN4 |

ESP32 ko USB charger se power do. **VIN** pin par USB ka 5 V aata hai, wahi relay ki coil chalata hai
(4 relay ~300 mA + ESP32 ~250 mA, 1 A charger kaafi hai).

**Hi-Link HLK-5M05 use karo to**: 220 V → (fuse) → Hi-Link `AC` pins; Hi-Link `+5V` → ESP32 `VIN` **aur** relay `JD-VCC`;
Hi-Link `-` → GND. Tab USB charger nahi chahiye. Is case me ESP32 par code daalte waqt Hi-Link ki bijli band rakho.

## 3. 220 V wiring (relay ↔ light/pankha)

Har relay par 3 screw hain: **NO** (Normally Open), **COM** (Common), **NC** (Normally Closed).
Hum **COM aur NO** use karenge, matlab relay OFF ho to bijli band rahegi.

### Tareeka A (recommended): switch ESP32 ko batata hai, relay bijli deta hai

Deewar ka switch ab 220 V nahi chalata. Woh sirf ESP32 ko signal deta hai ki "palta gaya".
Bijli sirf relay deta hai. Isliye **switch se bhi aur avatar se bhi, dono se ON/OFF hoga**, aur
ESP32 ko hamesha pata rahega ki light jal rahi hai ya nahi.

```
 220 V side:
  Phase (L) ──── COM [ Relay ] NO ──────────────► Light / Fan
  Neutral (N) ──────────────────────────────────► Light / Fan

 Low-voltage side (sirf 3.3 V, koi khatra nahi):
  ESP32 GPIO 32 ───── [Deewar ka switch 1] ───── ESP32 GND
```

Kaise karna hai (**MCB band karke**):
1. Deewar ke switch ke dono 220 V taar **switch se nikaalo**.
2. Phase wala taar → relay ka **COM**. Light ki taraf jaane wala taar → relay ka **NO**. (Dono taar aapas me nahi chhoone chahiye.)
3. Ab switch ke dono terminal khaali hain. Unme **patli jumper wire** lagao: ek terminal → ESP32 GPIO, doosra → ESP32 GND.

| Switch | Ek terminal | Doosra terminal |
|---|---|---|
| Light 1 ka switch | GPIO 32 | GND |
| Light 2 ka switch | GPIO 33 | GND |
| Fan ka switch | GPIO 25 | GND |
| Spare switch | GPIO 26 | GND |

Switch ko kisi bhi taraf palto, light ulti ho jaati hai (seedhi ki light jaisa). Matlab avatar ne light ON ki,
aap switch palto to OFF ho jaayegi. Switch kis taraf hai, isse fark nahi padta.

⚠️ **Zaroori:**
- Switch ke terminals par ab **220 V ka koi taar nahi** rehna chahiye. Agar 220 V aur ESP32 ki taar ek hi switch par aa gaye, to ESP32 jal jaayega aur switch chhoona khatarnak hoga.
- 220 V ke taar aur ESP32 ke patle taar **alag-alag** rakho, tape se bandh kar.
- Ye tareeka ESP32 par chalta hai. ESP32 ki bijli band ho to switch bhi kaam nahi karega.
  **Wi-Fi band ho to bhi switch chalenge**, kyunki switch seedha ESP32 se juda hai.
- Code me `USE_WALL_SWITCHES = true` already hai.

### Tareeka B: relay ko switch ke saath parallel jodo (sabse aasaan, par kamzor)

```
  Phase (L) ──────┬──────── [Deewar ka switch] ────────┬──────► Light / Fan
                  └──── COM [ Relay ] NO ───────────────┘
  Neutral (N) ──────────────────────────────────────────────────► Light / Fan
```

ESP32 kharab ho tab bhi switch chalega. Par switch ON ho to avatar light **band nahi kar sakta**, kyunki
dono me se koi ek bhi bijli de sakta hai. Ye tareeka chuno to code me `USE_WALL_SWITCHES = false` kar do.

### Pankha
- Pankhe ka regulator jaisa hai waisa rehne do. Relay pankhe ke **switch wali jagah** lagega, regulator ki jagah nahi.
- Avatar sirf ON/OFF karega, speed regulator se hi badlegi.

### Har channel ke liye
| Relay | COM | NO | Switch (Tareeka A) |
|---|---|---|---|
| Relay 1 (IN1) | Light 1 ka phase taar | Light 1 ki taraf jaane wala taar | GPIO 32 + GND |
| Relay 2 (IN2) | Light 2 ka phase taar | Light 2 ki taraf jaane wala taar | GPIO 33 + GND |
| Relay 3 (IN3) | Fan ka phase taar | Fan ki taraf jaane wala taar | GPIO 25 + GND |
| Relay 4 (IN4) | Spare | Spare | GPIO 26 + GND |

Ek hi board ke saare switch aksar ek hi phase se chalte hain. Tab ek phase taar se chhote taar nikaal kar
saare COM tak le ja sakte ho.

## 4. Code daalna (Arduino IDE)

1. **Arduino IDE 2** install karo: <https://www.arduino.cc/en/software>
2. *File → Preferences → Additional boards manager URLs* me ye daalo:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. *Tools → Board → Boards Manager* me **esp32** (Espressif Systems) install karo.
4. `esp32/room_control/room_control.ino` kholo.
5. Usi folder me `secrets.example.h` ki copy banao, naam `secrets.h` rakho, aur apna Wi-Fi naam + password likho.
   (ESP32 sirf **2.4 GHz** Wi-Fi se judta hai, 5 GHz se nahi.)
6. *Tools → Board* → **ESP32 Dev Module**, *Tools → Port* → jo COM port aaye.
7. **Upload** (→ button) dabao. "Connecting..." par atak jaaye to ESP32 ka **BOOT** button daba kar rakho.
8. *Tools → Serial Monitor*, speed **115200**. Ye dikhega:
   ```
   [wifi] juda! IP: 192.168.1.50  ->  http://room.local
   ```

## 5. Test karo (220 V jodne se PEHLE)

Pehle sirf ESP32 + relay module (bina 220 V) test karo:
1. Phone usi Wi-Fi par ho. Browser me `http://room.local` kholo (na khule to Serial Monitor wala IP, jaise `http://192.168.1.50`).
2. Buttons dabao. Relay **"click"** karega aur uski LED jalegi.
3. Sab theek ho tabhi MCB band karke 220 V wiring karo.

Avatar ke liye API (Pi yahi use karega):
```
http://room.local/api/status
http://room.local/api/set?device=light1&state=on
http://room.local/api/set?device=fan&state=off
http://room.local/api/set?device=all&state=off
```

**Router me IP fix kar do** (DHCP reservation, ESP32 ke naam "room" par), taaki IP kabhi na badle.

## 6. Dikkat aaye to

| Dikkat | Kya karo |
|---|---|
| Neeli LED jhapak rahi hai | Wi-Fi nahi mila: naam/password check karo, 2.4 GHz hona chahiye |
| Button dabaane par ulta kaam (OFF par ON) | Code me `RELAY_ACTIVE_LOW = false` karo |
| Relay click karta hai par LED dheemi / relay OFF nahi hota | JD-VCC jumper hatao aur wiring section 2 jaisi karo |
| ESP32 baar-baar restart hota hai jab relay chalta hai | Charger kamzor hai: 2 A wala lagao |
| `room.local` nahi khulta | IP se kholo; Windows/Android par kabhi-kabhi `.local` nahi chalta (Pi par chalta hai) |
| Switch palatne par light 2 baar jalti-bujhti hai | Code me `DEBOUNCE_MS` ko 60 se 120 kar do |
| Switch se kuch nahi hota | Serial Monitor me `[switch] ... palta` aata hai? Nahi aata to switch ki taar GPIO/GND check karo |
| Bijli jaane ke baad sab OFF chahiye | Code me `RESTORE_AFTER_POWER_CUT = false` karo |

## 7. Taali (sound sensor) se light

2 taali = Light 1 ON, phir 2 taali = OFF. Disco chal raha ho tab taali nahi suni jaati.

| Sound sensor pin | ESP32 |
|---|---|
| `+` / VCC | 3V3 |
| `G` / GND | GND |
| `AO` | **D34** |
| `DO` | kuch nahi |

Code AO pin se awaaz ka level padhta hai (`CLAP_ANALOG = true`), isliye sensor ka pech ghumaane ki zaroorat nahi.
**Sensitivity phone se:** page ke neeche "Taali sensitivity" me *Abhi ki awaaz* number dikhta hai.
Taali bajao aur dekho kitna aata hai (maan lo 600), baat karke dekho (maan lo 100).
Slider ko dono ke beech rakho (maan lo 300). Ye ESP32 me yaad reh jaata hai.
Sensor dibbe ke **bahar**, kamre ki taraf, pankhe se door lagao.

Sirf `DO` wala (3 pin) sensor ho to code me `CLAP_ANALOG = false` karo aur `DO` ko **D27** par lagao; tab sensitivity sensor ke pech se hoti hai.

## 8. Disco light

Phone page par **Disco** button, ya `http://room.local/api/disco?state=on` (`&minutes=10` bhi de sakte ho, max 30).
3 mode apne aap random badalte hain: **slow** (aaram se), **fast** (ekdum jaldi), **beat** (pattern).
5 minute baad khud band, aur light pehle jaisi ho jaati hai. Switch, phone ya avatar se light ON/OFF karte hi disco band.

⚠️ Har jhapak par relay "tak" karta hai. Relay ~1 lakh baar chalta hai, 5 minute ka disco ~500–800 baar.
Kabhi-kabhi ke liye theek hai; roz lamba disco chahiye to relay ki jagah **SSR (solid state relay)** module lagao.
Sirf **LED bulb** par chalao. **Tubelight / CFL par disco mat chalao**, woh kharab ho jaate hain.

## 9. Fit karne ke baad naya code (OTA, Wi-Fi se)

Laptop aur ESP32 ek hi Wi-Fi par hon. Arduino IDE me *Select Board → Port* me **"room at 192.168.x.x"** dikhega.
Use chuno aur Upload dabao. USB ki zaroorat nahi. (Port na dikhe to IDE band karke kholo.)
Pehli baar ye code **USB se** hi daalna hai, uske baad Wi-Fi se.

## 10. Frame se bolkar chalana

Frame (Pi) ESP32 ko ghar ke Wi-Fi par command bhejta hai (`config/settings.toml` → `[home]`, `url = "http://192.168.1.200"`).
Internet nahi chahiye. AI se pehle pakda jaata hai, isliye jawab turant aata hai.

| Bolo | Kya hoga |
|---|---|
| "लाइट जला दो" / "light on karo" / "turn on the light" | Light 1 ON |
| "लाइट बंद करो" / "light band kar do" | Light 1 OFF |
| "पंखा चलाओ" / "pankha chala do" | Fan ON |
| "पंखा बंद करो" / "fan off" | Fan OFF |
| "सब बंद कर दो" / "सब चालू करो" | Light + fan dono |
| "डिस्को लाइट ऑन" / "डिस्को बंद करो" | Disco shuru / band |
| "लाइट जल रही है क्या?" / "पंखा चल रहा है क्या?" | Abhi ki halat bata deta hai |

Lambi baat (10 shabd se zyada) ya beeta hua samay ("kal light chali gayi thi") par kuch nahi badalta.
ESP32 na mile to frame bol deta hai ki sampark nahi ho raha.
