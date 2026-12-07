import { useEffect, useState } from 'react';

// Time and date at the top of the avatar screen ("10:42 PM" · "सोमवार, 7 दिसंबर 2026").
export default function TopClock() {
  const [now, setNow] = useState(() => new Date());
  useEffect(() => {
    const timer = setInterval(() => setNow(new Date()), 5000);  // minute changes show within 5 s
    return () => clearInterval(timer);
  }, []);
  const time = now.toLocaleTimeString('en-IN', { hour: 'numeric', minute: '2-digit', hour12: true }).toUpperCase();
  const date = now.toLocaleDateString('hi-IN', { weekday: 'long', day: 'numeric', month: 'long', year: 'numeric' });
  return <div className="top-clock" aria-label={`${time}, ${date}`}>
    <b>{time}</b><span>{date}</span>
  </div>;
}
