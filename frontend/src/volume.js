// Avatar voice volume (0–100 %), remembered by the browser. Changes apply even mid-sentence.
const KEY = 'avatarVolume';
const listeners = new Set();
let level = (() => { try { const v = Number(localStorage.getItem(KEY)); return localStorage.getItem(KEY) !== null && Number.isFinite(v) ? v : .8; } catch { return .8; } })();

export const getVolume = () => level;
// What the ear hears: the slider position is cubed (like a real volume knob), so 50 % on the
// bar is clearly quieter (−18 dB) instead of barely different. Use this for the audio gain.
export const volumeGain = (value = level) => value ** 3;
export function setVolume(value) {
  level = Math.round(Math.max(0, Math.min(1, value)) * 20) / 20;  // 5 % steps
  try { localStorage.setItem(KEY, String(level)); } catch { /* not saved */ }
  listeners.forEach(listener => listener(level));
  return level;
}
export function onVolume(listener) { listeners.add(listener); return () => listeners.delete(listener); }

// Small speaker (settings.toml [display] small_speaker, on for the Pi): cut the deep bass a 3–5 W
// speaker cannot play (it only distorts) and even out loud syllables so nothing clips.
let smallSpeaker = false;
export const setSmallSpeaker = on => { smallSpeaker = !!on; };
export function speakerOutput(context, input) {
  if (!smallSpeaker) { input.connect(context.destination); return; }
  const lowCut = context.createBiquadFilter();
  lowCut.type = 'highpass'; lowCut.frequency.value = 180; lowCut.Q.value = .7;
  const presence = context.createBiquadFilter();  // a little clarity for speech
  presence.type = 'peaking'; presence.frequency.value = 2800; presence.Q.value = 1; presence.gain.value = 2.5;
  const limiter = context.createDynamicsCompressor();
  limiter.threshold.value = -16; limiter.knee.value = 8; limiter.ratio.value = 4;
  limiter.attack.value = .003; limiter.release.value = .2;
  const trim = context.createGain(); trim.gain.value = .85;  // headroom so the amp never clips
  input.connect(lowCut).connect(presence).connect(limiter).connect(trim).connect(context.destination);
}

// A short soft beep at the new level, so you hear how loud it is while adjusting.
let beepContext = null;
export function beep() {
  try {
    beepContext ||= new (window.AudioContext || window.webkitAudioContext)();
    const now = beepContext.currentTime, tone = beepContext.createOscillator(), gain = beepContext.createGain();
    tone.frequency.value = 660;
    gain.gain.setValueAtTime(0, now);
    gain.gain.linearRampToValueAtTime(.35 * volumeGain(), now + .02);
    gain.gain.linearRampToValueAtTime(0, now + .16);
    tone.connect(gain).connect(beepContext.destination);
    tone.start(now); tone.stop(now + .18);
  } catch { /* no sound available */ }
}
