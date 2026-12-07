import { useEffect, useState } from 'react';

// Start-up animation: a glowing AI core spins up and "wakes", then fades away to reveal the
// avatar. Stays at least ~3 s, and until the avatar is ready (at most 9 s).
const LINES = ['न्यूरल कोर शुरू हो रहा है…', 'आवाज़ और चेहरा जुड़ रहे हैं…', 'कैमरा और सुनना तैयार…', 'सब तैयार ✨'];

export default function IntroSplash({ ready }) {
  const [step, setStep] = useState(0);
  const [minDone, setMinDone] = useState(false);
  const [gone, setGone] = useState(false);
  useEffect(() => {
    const ticks = [700, 1500, 2300].map((ms, i) => setTimeout(() => setStep(i + 1), ms));
    const min = setTimeout(() => setMinDone(true), 3000);
    const max = setTimeout(() => setGone(true), 9000);
    return () => { ticks.forEach(clearTimeout); clearTimeout(min); clearTimeout(max); };
  }, []);
  const leaving = gone || (minDone && ready);
  const [removed, setRemoved] = useState(false);
  useEffect(() => { if (leaving) { const t = setTimeout(() => setRemoved(true), 900); return () => clearTimeout(t); } }, [leaving]);
  if (removed) return null;
  return <div className={`intro-splash ${leaving ? 'leaving' : ''}`} aria-hidden="true">
    <div className="intro-core">
      <i className="ring r1"/><i className="ring r2"/><i className="ring r3"/>
      <span className="orb"/>
    </div>
    <div className="intro-scan"/>
    <p className="intro-title"><b>AI</b> जाग रहा है</p>
    <p className="intro-line" key={step}>{LINES[Math.min(step, LINES.length - 1)]}</p>
    <div className="intro-bar"><i style={{ width: `${Math.min(100, (step + 1) * 25)}%` }}/></div>
  </div>;
}
