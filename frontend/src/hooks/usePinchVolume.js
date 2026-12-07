import { useEffect } from 'react';
import { getVolume, setVolume } from '../volume';

// Two-finger volume: hold up a hand with the thumb and index finger out and the other three
// fingers folded, then open (louder) or close (quieter) the gap between thumb and index tip.
// Works with either hand. The volume bar pops up while you do it.
export const pinch = { active: false, at: -1e9 };  // read by the feeling reactions: no "2 fingers!" remark meanwhile

const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
const CLOSED = .25, OPEN = 1.1;  // thumb–index gap, in hand sizes (wrist → middle knuckle)

export function pinchRatio(p) {
  if (!p || p.length < 21) return null;
  const size = dist(p[0], p[9]), wrist = p[0];
  if (size < .03) return null;
  const folded = [12, 16, 20].every(tip => dist(p[tip], wrist) < dist(p[tip - 2], wrist) * 1.05);
  const indexOut = dist(p[8], wrist) > dist(p[6], wrist);
  const thumbOut = dist(p[4], p[9]) > size * .55;  // pointing with the thumb tucked in is not a pinch
  return folded && indexOut && thumbOut ? dist(p[4], p[8]) / size : null;
}

export function usePinchVolume(latest, enabled) {
  useEffect(() => {
    if (!enabled) return;
    let seen = '', streak = 0, smooth = null;
    const timer = setInterval(() => {
      const now = performance.now();
      if (now - pinch.at > 1500) pinch.active = false;
      const hands = latest.current?.analysis?.hands || [];
      const key = JSON.stringify(hands[0]?.[4] || '') + JSON.stringify(hands[0]?.[8] || '');
      if (key === seen) return;  // the same reading repeats until the next analysis
      seen = key;
      const ratio = hands.map(pinchRatio).find(r => r !== null);
      if (ratio === undefined) { streak = 0; smooth = null; return; }
      pinch.at = now;
      if (++streak < 2) return;  // held for two readings: it is on purpose
      pinch.active = true;
      const level = Math.max(0, Math.min(1, (ratio - CLOSED) / (OPEN - CLOSED)));
      smooth = smooth === null ? level : smooth * .4 + level * .6;
      if (Math.abs(smooth - getVolume()) >= .05) setVolume(smooth);
    }, 100);
    return () => clearInterval(timer);
  }, [latest, enabled]);
}
