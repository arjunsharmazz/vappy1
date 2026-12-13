"""Room control (ESP32) sentences: what is understood, what is sent, what is said back.
The ESP32 is faked: nothing here touches the real board."""
import unittest
from unittest.mock import patch

from app.brain import home, skills


def parse(text):
    return home.parse(skills._clean(text))


class ParseTests(unittest.TestCase):
    def test_commands(self):
        cases = {
            "लाइट जला दो": ("light", "on"),
            "लाइट ऑन करो": ("light", "on"),
            "light band kar do": ("light", "off"),
            "turn on the light": ("light", "on"),
            "पंखा चलाओ": ("fan", "on"),
            "पंखा बंद करो": ("fan", "off"),
            "fan off": ("fan", "off"),
            "pankha chala do": ("fan", "on"),
            "सब बंद कर दो": ("all", "off"),
            "लाइट और पंखा दोनों चालू करो": ("all", "on"),
            "डिस्को लाइट ऑन": ("disco", "on"),
            "disco chalao": ("disco", "on"),
            "डिस्को बंद करो": ("disco", "off"),
            "लाइट जल रही है क्या?": ("light", "status"),
            "is the fan on?": ("fan", "status"),
        }
        for text, (what, action) in cases.items():
            with self.subTest(text=text):
                self.assertEqual(parse(text), {"what": what, "action": action})

    def test_not_commands(self):
        for text in ["कल रात लाइट चली गई थी", "the light was off yesterday", "आज मौसम कैसा है",
                     "light", "mujhe on ya off nahi pata light ka",
                     "मुझे एक कहानी सुनाओ जिसमें एक लड़का रात को अपने कमरे की लाइट जलाता है और फिर सो जाता है"]:
            with self.subTest(text=text):
                self.assertIsNone(parse(text))


class FakeEsp:
    def __init__(self, light=False, fan=False, disco=False):
        self.state = {"light1": light, "fan": fan}
        self.disco = disco
        self.calls = []

    def __call__(self, path, **params):
        self.calls.append((path, params))
        if path == "/api/set":
            self.state[params["device"]] = params["state"] == "on"
            self.disco = False
        elif path == "/api/disco":
            self.disco = params["state"] == "on"
        return {"devices": [{"id": k, "on": v} for k, v in self.state.items()],
                "disco": {"on": self.disco, "device": "light1"} if self.disco else {"on": False}}


class HandleTests(unittest.TestCase):
    def run_with(self, esp, text):
        with patch.object(home, "_call", esp):
            return skills.handle("test-avatar", text)

    def test_light_on_sends_and_answers_in_hindi(self):
        esp = FakeEsp()
        result = self.run_with(esp, "लाइट जला दो")
        self.assertEqual(result["intents"], ["home"])
        self.assertIn("लाइट जला दी", result["reply"])
        self.assertIn(("/api/set", {"device": "light1", "state": "on"}), esp.calls)
        self.assertTrue(esp.state["light1"])

    def test_already_on_sends_nothing(self):
        esp = FakeEsp(fan=True)
        result = self.run_with(esp, "pankha chala do")
        self.assertIn("पहले से", result["reply"])
        self.assertEqual([c for c in esp.calls if c[0] == "/api/set"], [])

    def test_all_off_switches_light_and_fan_only(self):
        esp = FakeEsp(light=True, fan=True)
        self.run_with(esp, "sab band kar do")
        sent = sorted(c[1]["device"] for c in esp.calls if c[0] == "/api/set")
        self.assertEqual(sent, ["fan", "light1"])
        self.assertEqual(esp.state, {"light1": False, "fan": False})

    def test_disco_and_status(self):
        esp = FakeEsp()
        self.assertIn("डिस्को शुरू", self.run_with(esp, "डिस्को लाइट ऑन")["reply"])
        self.assertTrue(esp.disco)
        self.assertIn("डिस्को लाइट चल रही है", self.run_with(esp, "लाइट जल रही है क्या")["reply"])
        # "light on" during disco is not "already on": it stops the disco and keeps the light on
        self.run_with(esp, "light on karo")
        self.assertFalse(esp.disco)
        self.assertTrue(esp.state["light1"])

    def test_english_reply(self):
        result = self.run_with(FakeEsp(), "turn on the fan")
        self.assertEqual(result["reply"], "Done, the fan is on.")

    def test_board_unreachable_says_so(self):
        def down(path, **params):
            raise OSError("timed out")
        result = self.run_with(down, "light on karo")
        self.assertIn("संपर्क नहीं", result["reply"])

    def test_other_sentences_untouched(self):
        with patch.object(home, "_call", side_effect=AssertionError("must not call ESP32")):
            self.assertIsNone(home.handle(skills._clean("आज मौसम कैसा है"), "hinglish"))


if __name__ == "__main__":
    unittest.main()
