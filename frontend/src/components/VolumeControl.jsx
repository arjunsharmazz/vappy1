import { useEffect, useRef, useState } from 'react';
import { beep, getVolume, onVolume, setVolume } from '../volume';

// Keys + / − (or ↑ / ↓) change the avatar's volume; a bar shows on the avatar for a moment.
// With `slider`, a permanent slider for the menu drawer instead.
export default function VolumeControl({ slider = false }) {
  const [level, setLevel] = useState(getVolume);
  const [shown, setShown] = useState(false);
  const hide = useRef(null);
  useEffect(() => onVolume(value => {
    setLevel(value); setShown(true);
    clearTimeout(hide.current); hide.current = setTimeout(() => setShown(false), 2200);
  }), []);
  useEffect(() => {
    if (slider) return;
    const onKey = event => {
      if (event.target instanceof HTMLInputElement || event.target instanceof HTMLTextAreaElement || event.ctrlKey || event.altKey) return;
      const step = ['+', '=', 'ArrowUp'].includes(event.key) ? .05 : ['-', '_', 'ArrowDown'].includes(event.key) ? -.05 : 0;
      if (!step) return;
      event.preventDefault(); setVolume(getVolume() + step); beep();
    };
    window.addEventListener('keydown', onKey);
    return () => { window.removeEventListener('keydown', onKey); clearTimeout(hide.current); };
  }, [slider]);
  const percent = Math.round(level * 100);
  const icon = percent === 0 ? '🔇' : percent < 40 ? '🔈' : percent < 75 ? '🔉' : '🔊';
  if (slider) return <label className="volume-slider">
    <span>{icon} आवाज़ · Volume</span>
    <input type="range" min="0" max="100" step="5" value={percent} aria-label="Avatar volume"
      onChange={event => setVolume(Number(event.target.value) / 100)} onPointerUp={beep} onKeyUp={beep}/>
    <b>{percent}%</b>
  </label>;
  return <div className={`volume-pop ${shown ? 'show' : ''}`} role="status" aria-live="polite" aria-label={`Volume ${percent}%`}>
    <button aria-label="Volume down" onClick={() => { setVolume(level - .05); beep(); }}>−</button>
    <span className="volume-icon">{icon}</span>
    <div className="volume-track"><i style={{ width: `${percent}%` }}/></div>
    <b>{percent}%</b>
    <button aria-label="Volume up" onClick={() => { setVolume(level + .05); beep(); }}>+</button>
  </div>;
}
