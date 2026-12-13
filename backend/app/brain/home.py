"""Room control through the ESP32 relay board (esp32/room_control): light, fan, disco.

Commands are caught before the language model, so they work offline and answer at once:
  "लाइट जला दो" / "light on karo" / "turn off the fan" / "पंखा बंद करो" / "सब बंद कर दो"
  "डिस्को लाइट ऑन" / "disco band karo"
  "लाइट जल रही है क्या?" (status)
Only short sentences count, and past tense ("light chali gayi thi") never switches anything.
The ESP32 is reached over the home Wi-Fi ([home] url in config/settings.toml); no internet needed.
"""
import json
import logging
import re
import urllib.parse
import urllib.request

from .style import finish
from ..settings import get_settings

log = logging.getLogger("home")

# Python's \b does not work inside Devanagari words (vowel signs are not "word" characters),
# so word edges are spelled out: no letter, digit or Devanagari sign on either side.
_EDGE_L = r"(?<![\wऀ-ॿ])"
_EDGE_R = r"(?![\wऀ-ॿ])"


def _words(*alternatives):
    return re.compile(_EDGE_L + "(?:" + "|".join(alternatives) + ")" + _EDGE_R)


LIGHT = _words(r"lights?", "lite", "laa?it", "bulb", "batti", "battiyan", "roshni",
               "लाइट", "लाईट", "लाइटें", "लाइट्स", "बत्ती", "बत्तियां", "बत्तियाँ", "बल्ब", "रोशनी")
FAN = _words(r"fans?", "pankha+", "pankhe", "पंखा", "पंखे", "पँखा", "फैन", "फ़ैन", "फेन")
DISCO = _words("disco", "डिस्को", "डिसको")
ALL = _words("sab", "sabhi", "saari", "sari", "saare", "sare", "sabkuch", "all", "everything",
             "सब", "सभी", "सारी", "सारे", "सबकुछ")
ON = _words(r"on", "chalu", "chaalu", "chala", "chalao", "chalaa", "chalado", "jala", "jalao", "jalado",
            "start", "shuru", "ऑन", "ओन", "आन", "चालू", "चला", "चलाओ", "चलादो", "चलाइए", "जला", "जलाओ",
            "जलादो", "जलाइए", "शुरू", "स्टार्ट")
OFF = _words("off", "band", "bandh", "bujha", "bujhao", "bujhado", "stop", "rok", "roko",
             "ऑफ", "ऑफ़", "आफ", "ओफ", "बंद", "बन्द", "बुझा", "बुझाओ", "बुझादो", "बुझाइए", "रोको", "रोक", "स्टॉप")
ASK = _words("kya", "is", "are", "status", "क्या")
REQUEST = _words("karo", "kar", "kardo", "kariye", "kijiye", "karna", "please", "plz", "do", "de", "dena",
                 "turn", "switch", "sakte", "sakti", "sakta", "करो", "कर", "करदो", "करिए", "कीजिए", "करना",
                 "दो", "दीजिए", "दे", "सकते", "सकती", "सकता")
PAST = _words("tha", "thi", "gaya", "gayi", "gai", "was", "were", "था", "थी", "थे", "गया", "गई", "गयी")
MAX_WORDS = 10
# Roman Hindi room words: "pankha chala do" is Hindi even though it is written in English letters.
HINGLISH = _words("karo", "kar", "kardo", "kariye", "kijiye", "pankha+", "pankhe", "band", "bandh", "chala",
                  "chalao", "chalado", "jala", "jalao", "jalado", "batti", "bujha", "bujhao", "sab", "sabhi",
                  "chalu", "chaalu", "kya", "hai", "roko", "dena")


def parse(clean):
    """What the sentence asks for: {'what': 'light'|'fan'|'all'|'disco', 'action': 'on'|'off'|'status'}, or None."""
    if len(clean.split()) > MAX_WORDS or PAST.search(clean):
        return None
    light, fan, disco, every = (bool(p.search(clean)) for p in (LIGHT, FAN, DISCO, ALL))
    on, off = bool(ON.search(clean)), bool(OFF.search(clean))
    if disco:
        if on and off:
            return None
        return {"what": "disco", "action": "off" if off else "on"}
    if not (light or fan or (every and (on or off))):
        return None
    what = "all" if (light and fan) or (every and not (light or fan)) else ("light" if light else "fan")
    asking = ASK.search(clean) and not REQUEST.search(clean)
    if asking:
        return {"what": what, "action": "status"}
    if on == off:  # neither, or both ("on ya off?")
        return None
    return {"what": what, "action": "on" if on else "off"}


def _call(path, **params):
    cfg = get_settings()["home"]
    if cfg["api_key"]:
        params["key"] = cfg["api_key"]
    url = cfg["url"].rstrip("/") + path + ("?" + urllib.parse.urlencode(params) if params else "")
    with urllib.request.urlopen(url, timeout=cfg["timeout_seconds"]) as response:
        return json.loads(response.read().decode("utf-8"))


def _say(lang, en, hi):
    return finish(en if lang == "en" else hi)


NAMES = {"light": ("the light", "लाइट"), "fan": ("the fan", "पंखा")}
DONE = {
    ("light", "on"): ("Done, the light is on.", "लाइट जला दी।"),
    ("light", "off"): ("Done, the light is off.", "लाइट बंद कर दी।"),
    ("fan", "on"): ("Done, the fan is on.", "पंखा चला दिया।"),
    ("fan", "off"): ("Done, the fan is off.", "पंखा बंद कर दिया।"),
    ("all", "on"): ("Done, the light and the fan are both on.", "लाइट और पंखा दोनों चालू कर दिए।"),
    ("all", "off"): ("Done, the light and the fan are both off.", "लाइट और पंखा दोनों बंद कर दिए।"),
}
ALREADY = {
    ("light", "on"): ("The light is already on.", "लाइट तो पहले से जल रही है।"),
    ("light", "off"): ("The light is already off.", "लाइट पहले से बंद है।"),
    ("fan", "on"): ("The fan is already on.", "पंखा तो पहले से चल रहा है।"),
    ("fan", "off"): ("The fan is already off.", "पंखा पहले से बंद है।"),
}


def _state_words(device, on, disco, lang):
    if device == "light":
        if disco:
            return "the disco light is running" if lang == "en" else "डिस्को लाइट चल रही है"
        if lang == "en":
            return "the light is on" if on else "the light is off"
        return "लाइट जल रही है" if on else "लाइट बंद है"
    if lang == "en":
        return "the fan is on" if on else "the fan is off"
    return "पंखा चल रहा है" if on else "पंखा बंद है"


def handle(clean, lang):
    """Return {'intents': ['home'], 'reply': str} for a room-control sentence, else None."""
    cfg = get_settings()["home"]
    if not cfg["enabled"]:
        return None
    command = parse(clean)
    if not command:
        return None
    what, action = command["what"], command["action"]
    if lang == "en" and HINGLISH.search(clean):
        lang = "hinglish"
    ids = {"light": cfg["light"], "fan": cfg["fan"]}
    try:
        status = _call("/api/status")
        states = {d["id"]: d["on"] for d in status.get("devices", [])}
        disco = status.get("disco", {})
        disco_on = bool(disco.get("on"))
        disco_light = disco_on and disco.get("device") == ids["light"]

        if what == "disco":
            if action == "on":
                _call("/api/disco", state="on", device=ids["light"], minutes=cfg["disco_minutes"])
                minutes = cfg["disco_minutes"]
                reply = _say(lang, f"Disco time! It will run for {minutes} minutes.",
                             f"डिस्को शुरू! {minutes} मिनट तक चलेगा।")
            elif not disco_on:
                reply = _say(lang, "The disco light isn't on.", "डिस्को तो चल ही नहीं रहा।")
            else:
                _call("/api/disco", state="off")
                reply = _say(lang, "Disco stopped.", "डिस्को बंद कर दिया।")
        elif action == "status":
            parts = [d for d in (["light", "fan"] if what == "all" else [what])]
            said = [_state_words(d, states.get(ids[d], False), d == "light" and disco_light, lang) for d in parts]
            joiner = " and " if lang == "en" else " और "
            reply = _say(lang, "Right now " + joiner.join(said) + ".", "अभी " + joiner.join(said) + "।")
        else:
            target = action == "on"
            targets = ["light", "fan"] if what == "all" else [what]
            if what != "all" and states.get(ids[what]) == target and not (what == "light" and disco_light):
                en, hi = ALREADY[(what, action)]
                return {"intents": ["home"], "reply": _say(lang, en, hi)}
            for device in targets:
                _call("/api/set", device=ids[device], state=action)
            en, hi = DONE[(what, action)]
            reply = _say(lang, en, hi)
        log.info("Room control: %s %s", what, action)
        return {"intents": ["home"], "reply": reply}
    except (OSError, ValueError) as error:  # URLError/timeouts are OSError; bad JSON is ValueError
        log.warning("Room controller (ESP32) not reachable at %s: %s", cfg["url"], error)
        return {"intents": ["home"], "reply": _say(
            lang, "I can't reach the room controller right now. Is the ESP32 switched on and on Wi-Fi?",
            "अभी कमरे की लाइट और पंखे वाले डिब्बे से संपर्क नहीं हो पा रहा। ESP32 चालू है और WiFi पर है ना?")}
