// Is file ki copy banao aur naam rakho: secrets.h  (secrets.h git me nahi jaati)
// Phir neeche apne ghar ke Wi-Fi ka naam aur password likho.

#pragma once

#define WIFI_SSID     "apne-wifi-ka-naam"
#define WIFI_PASSWORD "apne-wifi-ka-password"

// Optional: koi bhi secret shabd. Khali ("") chhodoge to chabi ki zaroorat nahi padegi.
// Agar likhoge, to har command ke saath ?key=... bhejna hoga (Pi ko bhi yahi shabd dena hoga).
#define API_KEY ""

// Optional: Wi-Fi se naya code daalte waqt (OTA) ye password poochha jaayega. Khali = koi password nahi.
#define OTA_PASSWORD ""
