"""Online brain: any OpenAI-compatible chat API (Google Gemini, Groq, OpenAI).

Used when an API key is set in config/.env; otherwise, or when the internet is down, the local
llama.cpp model answers instead (see llm_manager). Only the conversation text is sent.

Popular models are sometimes overloaded (HTTP 503) or slow to start. If the first word does not
arrive within `first_word_seconds`, the next model in `fallback_models` is tried at once, so the
person is never left waiting half a minute.
"""
import asyncio
import json
import logging
import time

import httpx

from ...settings import get_settings, online_key

log = logging.getLogger('brain.online')

# (base URL, default model, default fallbacks). Measured on this laptop in Nov 2026:
# gemini-3.5-flash-lite starts speaking in ~1.5 s with natural Hindi; gemini-3.5-flash is
# similar quality but was often ~25 s while Google's servers were busy.
PRESETS = {
    'gemini': ('https://generativelanguage.googleapis.com/v1beta/openai', 'gemini-3.5-flash-lite',
               ['gemini-flash-lite-latest', 'gemini-3.6-flash']),
    'groq': ('https://api.groq.com/openai/v1', 'llama-3.3-70b-versatile', []),
    'openai': ('https://api.openai.com/v1', 'gpt-5-mini', []),
}
# After every model failed (no internet, quota) the local model answers for a while instead of
# every reply first waiting for network timeouts.
RETRY_SECONDS = 20
# No first word from the first model within this time → the second model is asked as well.
HEDGE_SECONDS = 2.0
RETRYABLE = {408, 429, 500, 502, 503, 504}
_shared = {}


def _client():
    """One open connection to the AI service, reused every turn (no new TLS handshake each
    reply: ~0.3–0.6 s saved, more on a Raspberry Pi). One per event loop.
    IPv4 only: on home networks with half-working IPv6 (common with Pi Wi-Fi) Python would try
    IPv6 first and fail although the browser shows the internet working."""
    loop = asyncio.get_running_loop()
    client = _shared.get(id(loop))
    if client is None or client.is_closed:
        _shared.clear()  # an old loop's client cannot be used here
        client = _shared[id(loop)] = httpx.AsyncClient(transport=httpx.AsyncHTTPTransport(
            local_address='0.0.0.0', retries=1, limits=httpx.Limits(max_keepalive_connections=4, keepalive_expiry=60)))
    return client


def classify(error):
    """Why a call to the AI service failed, in words the status light and the avatar can use."""
    text = str(error)
    if 'HTTP 429' in text:
        return 'limit'      # too many questions per minute (free API key)
    if 'HTTP 401' in text or 'HTTP 403' in text or ('HTTP 400' in text and 'key' in text.lower()):
        return 'key'        # API key wrong or not allowed
    if isinstance(error, (httpx.ConnectError, httpx.ConnectTimeout, OSError)) or 'getaddrinfo' in text:
        return 'offline'    # cannot reach the internet / DNS / clock (certificate) problem
    if isinstance(error, httpx.TimeoutException):
        return 'slow'
    if 'HTTP 5' in text:
        return 'server'     # Google's side is busy
    return 'error'


class Health:
    """How the last real calls to the AI service went: shown as the status light at the top."""
    def __init__(self):
        self.kind, self.detail, self.latency_ms, self.at = 'unknown', '', None, 0.0

    def ok(self, ms):
        self.kind, self.detail, self.latency_ms, self.at = 'ok', '', round(ms), time.monotonic()

    def failed(self, error):
        self.kind, self.at = classify(error), time.monotonic()
        self.detail = (str(error) or type(error).__name__)[:160]
        return self.kind


health = Health()


class Retryable(Exception):
    pass


class OnlineEngine:
    def __init__(self):
        self.failed_at = 0.0

    @staticmethod
    def config():
        cfg = get_settings()['online_ai']
        base, model, fallbacks = PRESETS.get(cfg['provider'], ('', '', []))
        configured = [m.strip() for m in cfg['fallback_models'].split(',') if m.strip()] if cfg['fallback_models'] else fallbacks
        model = cfg['model'] or model
        return {**cfg, 'base_url': (cfg['base_url'] or base).rstrip('/'), 'model': model,
                'models': [model] + [m for m in configured if m != model]}

    def configured(self):
        cfg = self.config()
        return bool(cfg['provider'] != 'none' and online_key() and cfg['base_url'] and cfg['model'])

    def available(self):
        # Without the local model there is nothing better to switch to: always try the internet
        # again (one hiccup used to make every answer "internet is slow" for 20 s).
        if not get_settings()['llm']['local_fallback']:
            return self.configured()
        return self.configured() and time.monotonic() - self.failed_at >= RETRY_SECONDS

    def name(self):
        cfg = self.config()
        return f"{cfg['provider']}:{cfg['model']}"

    async def stream(self, messages):
        """Hedged: ask the first model; if it has not started answering within HEDGE_SECONDS (or it
        fails), ask the second one too and use whichever answers first. Busy/slow servers were the
        main cause of long waits (measured 11 s, 503s, timeouts on single models)."""
        cfg = self.config()
        models = cfg['models'][:2]
        queue = asyncio.Queue()

        async def run(index):
            try:
                async for token in self._stream_model(cfg, models[index], messages):
                    await queue.put((index, 'token', token))
                await queue.put((index, 'done', None))
            except Exception as error:  # reported through the queue
                await queue.put((index, 'error', error))

        tasks = {0: asyncio.create_task(run(0))}
        deadline = time.monotonic() + HEDGE_SECONDS
        winner, failures = None, []
        try:
            while True:
                hedge_possible = winner is None and len(models) > 1 and 1 not in tasks
                wait = max(0.0, deadline - time.monotonic()) if hedge_possible else None
                try:
                    index, kind, value = await asyncio.wait_for(queue.get(), wait)
                except asyncio.TimeoutError:
                    log.info('Model %s slow to start; asking %s too', models[0], models[1])
                    tasks[1] = asyncio.create_task(run(1))
                    continue
                if winner is None:
                    if kind == 'token':
                        winner = index
                        self.used = models[index]
                        for other, task in tasks.items():
                            if other != index:
                                task.cancel()
                        yield value
                    elif kind == 'error':
                        failures.append(value)
                        log.warning('Online model %s failed (%s)', models[index], str(value)[:120] or type(value).__name__)
                        if hedge_possible:
                            tasks[1] = asyncio.create_task(run(1))
                        elif len(failures) >= len(tasks):
                            self.failed_at = time.monotonic()
                            # A 429 on one model and a timeout on the other: the clearer reason wins.
                            kinds = [classify(f) for f in failures]
                            worst = next((f for k in ('offline', 'key', 'limit') for f, fk in zip(failures, kinds) if fk == k), failures[-1])
                            health.failed(worst)
                            raise RuntimeError(f'Online AI unavailable: {worst}')
                    else:  # an empty answer
                        return
                elif index == winner:
                    if kind == 'token':
                        yield value
                    elif kind == 'done':
                        return
                    else:
                        raise RuntimeError('The online AI stopped mid-answer.')
        finally:
            for task in tasks.values():
                task.cancel()

    async def _stream_model(self, cfg, model, messages):
        body = {'model': model, 'messages': messages, 'stream': True,
                'max_tokens': cfg['max_tokens'], 'temperature': cfg['temperature']}
        # Gemini 3 models always think a little by themselves; a set level asks for more (slower).
        if cfg['thinking'] and cfg['provider'] in ('gemini', 'openai'):
            body['reasoning_effort'] = cfg['thinking']
        headers = {'Authorization': f'Bearer {online_key()}'}
        # The read timeout bounds the wait for the first word (and any later pause).
        timeout = httpx.Timeout(max(3, cfg['first_word_seconds']), connect=5)
        client = _client()  # shared, kept open between turns
        started_at, thinking_retry, stale_retry = time.monotonic(), False, False
        while True:
            said = False
            try:
                async with client.stream('POST', cfg['base_url'] + '/chat/completions',
                                         json=body, headers=headers, timeout=timeout) as response:
                    if response.status_code == 400 and not thinking_retry and 'reasoning_effort' in body:
                        # This model has no adjustable thinking; ask again without it.
                        await response.aread()
                        body.pop('reasoning_effort')
                        thinking_retry = True
                        continue
                    if response.status_code >= 400:
                        detail = (await response.aread()).decode('utf-8', 'replace')[:300]
                        kind = Retryable if response.status_code in RETRYABLE or response.status_code == 404 else RuntimeError
                        raise kind(f'HTTP {response.status_code}: {detail}')
                    async for line in response.aiter_lines():
                        if not line.startswith('data: '):
                            continue
                        if line[6:].strip() == '[DONE]':
                            return
                        data = json.loads(line[6:])
                        choices = data.get('choices') or [{}]
                        content = (choices[0].get('delta') or {}).get('content')
                        if content:
                            if not said:
                                health.ok((time.monotonic() - started_at) * 1000)
                            said = True
                            yield content
                    return
            except (httpx.RemoteProtocolError, httpx.ReadError, httpx.WriteError) as error:
                # A kept-open connection the server had quietly closed: once more on a fresh one.
                if said or stale_retry:
                    raise
                stale_retry = True
                log.info('AI connection was closed by the server (%s); retrying once', type(error).__name__)


online = OnlineEngine()
