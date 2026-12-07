#!/usr/bin/env bash
# Asks the AI one tiny question with the same code and key the frame uses, and prints the exact
# reason if it fails. The key itself is never printed (only its length and last 4 characters).
# Usage:  bash scripts/pi/check-ai.sh
cd "$(dirname "$0")/../.." || exit 1
echo "Pi clock: $(date)   (wrong date/year = internet certificates fail)"
cd backend && .venv/bin/python - <<'EOF'
import asyncio, time
import httpx
from app.settings import online_key, get_settings
from app.services.local_ai.online_llm import online

key = online_key()
cfg = online.config()
print(f"provider: {cfg['provider']}   key length: {len(key)}   key ends with: ...{key[-4:] if key else '(none)'}")
if not key:
    print("RESULT: no API key found in config/.env"); raise SystemExit(1)
for model in cfg['models']:
    start = time.monotonic()
    try:
        with httpx.Client(transport=httpx.HTTPTransport(local_address='0.0.0.0'), timeout=20) as client:
            r = client.post(cfg['base_url'] + '/chat/completions',
                       headers={'Authorization': f'Bearer {key}'},
                       json={'model': model, 'messages': [{'role': 'user', 'content': 'Say hi'}], 'max_tokens': 20})
    except Exception as e:
        print(f"{model}: NETWORK ERROR {type(e).__name__}: {str(e)[:200]}"); continue
    ms = round((time.monotonic() - start) * 1000)
    if r.status_code == 200:
        print(f"{model}: OK in {ms} ms -> {r.json()['choices'][0]['message']['content']!r}")
    else:
        print(f"{model}: HTTP {r.status_code} -> {r.text[:400]}")
EOF
