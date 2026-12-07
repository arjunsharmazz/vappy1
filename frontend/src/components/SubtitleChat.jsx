import { useEffect, useRef } from 'react';

// Live subtitles over the bottom of the avatar, like a chat: what you said on the right, what the
// avatar says on the left, plus what it is doing right now (listening, understanding, thinking),
// so it always feels like someone is there. Transparent: only the bubbles are drawn.
const TAG = /^\s*\[(?:happy|laugh|sad|surprised|calm|caring)\]\s*/i;

function doing(status, female) {
  const v = female ? 'रही' : 'रहा', ready = female ? 'वाली' : 'वाला';
  return {
    ready:        { side: 'avatar', text: `👂 बोलिए, मैं सुन ${v} हूँ`, faint: true },
    hearing:      { side: 'you',    text: `🎙 सुन ${v} हूँ…`, live: true },
    transcribing: { side: 'you',    text: `समझने की कोशिश कर ${v} हूँ`, dots: true },
    thinking:     { side: 'avatar', text: `🤔 सोच ${v} हूँ`, dots: true },
    voice:        { side: 'avatar', text: `बोलने ${ready} हूँ`, dots: true },
    paused:       { side: 'avatar', text: '⏸ कोई सामने नहीं है', faint: true },
  }[status];
}

export default function SubtitleChat({ messages, status, level = 0, female = false }) {
  const list = useRef(null);
  const shown = messages.slice(-4).map(m => ({ side: m.role === 'YOU' ? 'you' : 'avatar', text: (m.text || '').replace(TAG, '') }))
    .filter(m => m.text.trim());
  const now = doing(status, female);
  useEffect(() => { if (list.current) list.current.scrollTop = list.current.scrollHeight; });
  return <div className="subtitle-chat" ref={list} aria-live="polite" aria-label="Live subtitles">
    {shown.map((m, i) => <p key={`${i}-${m.side}`} className={`bubble ${m.side}`}>{m.text}</p>)}
    {now && <p className={`bubble ${now.side} status ${now.faint ? 'faint' : ''}`}>
      {now.text}
      {now.dots && <span className="typing"><i/><i/><i/></span>}
      {now.live && <span className="voice-bars" style={{ '--level': Math.min(1, level * 4) }}><i/><i/><i/><i/></span>}
    </p>}
  </div>;
}
