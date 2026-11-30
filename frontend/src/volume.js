// Avatar voice volume (0–100 %), remembered by the browser. Changes apply even mid-sentence.
const KEY = 'avatarVolume';
const listeners = new Set();
let level = (() => { try { const v = Number(localStorage.getItem(KEY)); return localStorage.getItem(KEY) !== null && Number.isFinite(v) ? v : .8; } catch { return .8; } })();

export const getVolume = () => level;
export function setVolume(value) {
  level = Math.round(Math.max(0, Math.min(1, value)) * 20) / 20;  // 5 % steps
  try { localStorage.setItem(KEY, String(level)); } catch { /* not saved */ }
  listeners.forEach(listener => listener(level));
  return level;
}
export function onVolume(listener) { listeners.add(listener); return () => listeners.delete(listener); }

// A short soft beep at the new level, so you hear how loud it is while adjusting.
let beepContext = null;
export function beep() {
  try {
    beepContext ||= new (window.AudioContext || window.webkitAudioContext)();
    const now = beepContext.currentTime, tone = beepContext.createOscillator(), gain = beepContext.createGain();
    tone.frequency.value = 660;
    gain.gain.setValueAtTime(0, now);
    gain.gain.linearRampToValueAtTime(.35 * level, now + .02);
    gain.gain.linearRampToValueAtTime(0, now + .16);
    tone.connect(gain).connect(beepContext.destination);
    tone.start(now); tone.stop(now + .18);
  } catch { /* no sound available */ }
}
