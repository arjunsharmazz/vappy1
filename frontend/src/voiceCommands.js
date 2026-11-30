// Spoken commands handled by the frame itself, not by the AI ("इमेज चेंज करो" → next avatar).
const THING = /(इमेज|इमेज़|फ़ोटो|फोटो|तस्वीर|अवतार|अवतर|चेहरा|पिक्चर|image|photo|picture|pic|avatar|face)/i;
const CHANGE = /(चेंज|चेन्ज|बदल|बदलो|बदलें|स्विच|दूसर|अगल|नेक्स्ट|change|switch|next|another|other)/i;
const BACK = /(पिछल|पहले वाल|previous|back|last)/i;
const NOT = /(मत|नहीं|don'?t|not)/i;

// Returns 'next' | 'previous' | null. Only short sentences count, so talking *about* a photo
// ("मैंने कल फोटो बदली थी, फिर…") does not switch the avatar.
export function imageCommand(text) {
  const clean = (text || '').trim();
  if (!clean || clean.split(/\s+/).length > 8 || NOT.test(clean) || !THING.test(clean)) return null;
  if (BACK.test(clean)) return 'previous';
  return CHANGE.test(clean) ? 'next' : null;
}
