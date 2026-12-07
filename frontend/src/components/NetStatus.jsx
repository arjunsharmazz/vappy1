import { useEffect, useState } from 'react';

// Small light at the top-right of the avatar screen: is the internet / AI working right now?
function describe(s) {
  if (!s) return { tone: 'wait', text: 'जाँच रहा है…' };
  if (!s.internet) return { tone: 'bad', text: s.reason === 'dns' ? 'इंटरनेट नहीं (DNS)' : 'इंटरनेट नहीं' };
  if (!s.ai_configured) return { tone: 'warn', text: 'इंटरनेट ✓ · AI key नहीं' };
  if (s.ai === 'key') return { tone: 'warn', text: 'इंटरनेट ✓ · API key गलत' };
  if (s.ai === 'limit') return { tone: 'warn', text: 'इंटरनेट ✓ · AI limit, 1 मिनट रुकें' };
  if (s.ai === 'slow' || s.ai === 'server') return { tone: 'warn', text: 'इंटरनेट ✓ · AI धीमा' };
  return { tone: 'ok', text: `इंटरनेट ✓${s.ai_ms ? ` · ${(s.ai_ms / 1000).toFixed(1)}s` : ''}` };
}

export default function NetStatus() {
  const [status, setStatus] = useState(null);
  useEffect(() => {
    let alive = true;
    const check = () => fetch('/health/net', { cache: 'no-store' })
      .then(r => r.ok ? r.json() : Promise.reject())
      .then(s => alive && setStatus(s))
      .catch(() => alive && setStatus({ internet: false, reason: 'backend' }));
    check();
    const timer = setInterval(check, 15000);
    window.addEventListener('online', check);
    window.addEventListener('offline', check);
    return () => { alive = false; clearInterval(timer); window.removeEventListener('online', check); window.removeEventListener('offline', check); };
  }, []);
  const { tone, text } = status?.reason === 'backend' ? { tone: 'bad', text: 'सर्वर बंद है' } : describe(status);
  return <div className={`net-status ${tone}`} role="status"><i/>{text}</div>;
}
