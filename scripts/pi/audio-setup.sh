#!/usr/bin/env bash
# One-time setup + test for the I2S microphone (INMP441) and amplifier (MAX98357A) on GPIO.
#   bash scripts/pi/audio-setup.sh
# Turns the I2S sound card on, tells PipeWire about it ("Frame Speaker" / "Frame Mic"), makes it
# the default for the browser, sets a safe volume, then plays a test sound and records the mic.
set -u
CARD="sndrpigooglevoi"
CONFIG=/boot/firmware/config.txt

# 1. Sound card on in the boot config (needs a reboot the first time).
if ! grep -q "^dtoverlay=googlevoicehat-soundcard" "$CONFIG"; then
  echo "Turning the I2S sound card on in $CONFIG ..."
  printf '\ndtparam=i2s=on\ndtoverlay=googlevoicehat-soundcard\n' | sudo tee -a "$CONFIG" >/dev/null
  echo ">>> Done. Now run:  sudo reboot   — then run this script once more."
  exit 0
fi
if ! aplay -l 2>/dev/null | grep -q "$CARD"; then
  echo ">>> The sound card is not visible yet. Run:  sudo reboot   then this script again."
  echo "    Still missing after a reboot? Check the wiring (amp DIN -> Pin 40, mic SD -> Pin 38, BCLK -> 12, LRC/WS -> 35)."
  exit 1
fi
echo "Sound card found."

# 2. Tell PipeWire where the speaker and the mic are.
mkdir -p ~/.config/pipewire/pipewire.conf.d
cat > ~/.config/pipewire/pipewire.conf.d/voicehat.conf <<EOF
context.objects = [
  { factory = adapter
    args = {
      factory.name     = api.alsa.pcm.sink
      node.name        = "voicehat-speaker"
      node.description = "Frame Speaker"
      media.class      = "Audio/Sink"
      api.alsa.path    = "plughw:CARD=$CARD,DEV=0"
      audio.channels   = 2
      audio.position   = [ FL FR ]
    }
  }
  { factory = adapter
    args = {
      factory.name     = api.alsa.pcm.source
      node.name        = "voicehat-mic"
      node.description = "Frame Mic"
      media.class      = "Audio/Source"
      api.alsa.path    = "plughw:CARD=$CARD,DEV=0"
      audio.channels   = 1
      audio.position   = [ MONO ]
    }
  }
]
EOF
systemctl --user restart pipewire wireplumber pipewire-pulse
sleep 4

# 3. Make them the default (WirePlumber remembers this after reboots) and set a safe volume.
node_id() { wpctl status | grep "$1" | grep -o '[0-9]\+\.' | head -1 | tr -d '.'; }
SPK=$(node_id "Frame Speaker"); MIC=$(node_id "Frame Mic")
if [ -z "$SPK" ] || [ -z "$MIC" ]; then
  echo ">>> PipeWire did not pick up the speaker/mic. Send a photo of:  journalctl --user -u pipewire -n 20"
  exit 1
fi
wpctl set-default "$SPK"; wpctl set-default "$MIC"
VOLUME="${1:-0.4}"
wpctl set-volume @DEFAULT_AUDIO_SINK@ "$VOLUME"
wpctl set-volume @DEFAULT_AUDIO_SOURCE@ 1.0
echo "Speaker = $SPK, Mic = $MIC, volume = $VOLUME"

# 4. Test: a voice says "Front left / Front right", then 4 seconds of your voice is recorded and played back.
echo; echo "=== Speaker test: you should hear 'Front Left ... Front Right' ==="
speaker-test -D default -c 2 -t wav -l 1 >/dev/null 2>&1
echo; echo "=== Mic test: speak now for 4 seconds ... ==="
arecord -D default -f S16_LE -r 16000 -c 1 -d 4 /tmp/mic-test.wav 2>/dev/null
echo "Playing back your recording ..."
aplay -D default /tmp/mic-test.wav 2>/dev/null
echo; echo "All done. Voice cracked/too loud?  bash scripts/pi/audio-setup.sh 0.25   (lower volume)"
echo "Then restart the frame:  sudo reboot"
