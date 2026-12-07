import { useEffect, useRef, useState } from 'react';

// Change the photo right on the avatar screen: ← / → (or P / N) on the keyboard, or tap the
// screen and pick a thumbnail. A strip of the ready-made avatars (avtars/ folder) shows for a
// few seconds, with the current one highlighted and its name.
export default function PhotoSwitcher({ library, currentId, onChange, onPick }) {
  const [shown, setShown] = useState(false);
  const hide = useRef(null);
  const actions = useRef({ onChange, onPick }); actions.current = { onChange, onPick };
  const show = () => { setShown(true); clearTimeout(hide.current); hide.current = setTimeout(() => setShown(false), 3500); };
  const go = direction => { actions.current.onChange(direction); show(); };

  useEffect(() => {
    const onKey = event => {
      if (event.target instanceof HTMLInputElement || event.target instanceof HTMLTextAreaElement || event.ctrlKey || event.altKey) return;
      const direction = ['ArrowRight', 'n', 'N'].includes(event.key) ? 'next' : ['ArrowLeft', 'p', 'P'].includes(event.key) ? 'previous' : null;
      if (!direction) return;
      event.preventDefault(); go(direction);
    };
    const onPointer = () => show();  // a tap or click anywhere shows the strip (touch screens)
    window.addEventListener('keydown', onKey);
    window.addEventListener('pointerdown', onPointer);
    return () => { window.removeEventListener('keydown', onKey); window.removeEventListener('pointerdown', onPointer); clearTimeout(hide.current); };
  }, []); // eslint-disable-line react-hooks/exhaustive-deps

  // Whenever the photo changes (keys, tap or the voice command "इमेज चेंज करो"), show its name briefly.
  const first = useRef(true);
  useEffect(() => { if (first.current) { first.current = false; return; } if (currentId) show(); }, [currentId]); // eslint-disable-line react-hooks/exhaustive-deps

  if (library.length < 2) return null;
  const at = library.findIndex(item => item.avatar_id === currentId);
  return <div className={`photo-switcher ${shown ? 'show' : ''}`} role="group" aria-label="Change photo" aria-hidden={!shown}>
    <button className="photo-arrow" aria-label="Previous photo" onClick={() => go('previous')}>‹</button>
    <div className="photo-strip">
      {library.map((item, index) => <button key={item.avatar_id} className={index === at ? 'active' : ''} title={item.name}
        aria-label={`Open ${item.name}`} onClick={() => { actions.current.onPick(item); show(); }}>
        <img src={item.image_url} alt="" loading="lazy"/></button>)}
    </div>
    <button className="photo-arrow" aria-label="Next photo" onClick={() => go('next')}>›</button>
    <span className="photo-name">{at >= 0 ? `${library[at].name} · ${at + 1}/${library.length}` : `${library.length} photos`}</span>
  </div>;
}
