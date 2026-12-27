import { afterEach, describe, expect, it, vi } from 'vitest';
import { ApiError, command, getEvents, getReadings, getStatus, postEvent } from './api';

afterEach(() => vi.unstubAllGlobals());

describe('api', () => {
  it('posts an event change as form data and returns its seq', async () => {
    const f = vi.fn().mockResolvedValue(new Response('{"seq":7}', { status: 200 }));
    vi.stubGlobal('fetch', f);
    const seq = await postEvent({ op: 'create', kind: 'other', note: 'a | "b"' });
    const [url, init] = f.mock.calls[0];
    expect(url).toBe('/api/events');
    expect(init.method).toBe('POST');
    expect(String(init.body)).toBe('op=create&kind=other&note=a+%7C+%22b%22');
    expect(seq).toBe(7);
  });

  it('posts a command as form data', async () => {
    const f = vi.fn().mockResolvedValue(new Response('{"ok":true}', { status: 202 }));
    vi.stubGlobal('fetch', f);
    await command('reading');
    const [url, init] = f.mock.calls[0];
    expect(url).toBe('/api/command');
    expect(init.method).toBe('POST');
    expect(init.headers['Content-Type']).toBe('application/x-www-form-urlencoded');
    expect(String(init.body)).toBe('cmd=reading');
  });

  it('throws ApiError with the device message', async () => {
    vi.stubGlobal('fetch', vi.fn().mockResolvedValue(new Response('{"error":"busy: warmup"}', { status: 409 })));
    await expect(command('reading')).rejects.toMatchObject({ status: 409, message: 'busy: warmup' });
    await expect(command('reading')).rejects.toBeInstanceOf(ApiError);
  });

  it('throws ApiError status 0 on network failure', async () => {
    vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new TypeError('Failed to fetch')));
    await expect(command('reading')).rejects.toMatchObject({ status: 0 });
  });

  it('times out after 10 s with status 0', async () => {
    vi.useFakeTimers();
    vi.stubGlobal('fetch', vi.fn((_u: string, init: RequestInit) =>
      new Promise((_r, rej) => init.signal!.addEventListener('abort', () => rej(new DOMException('aborted', 'AbortError'))))));
    const p = getStatus();
    const check = expect(p).rejects.toMatchObject({ status: 0, message: 'timed out' });
    await vi.advanceTimersByTimeAsync(10000);
    await check;
    vi.useRealTimers();
  });

  it('rejects a 2xx GET with a non-JSON body as bad response', async () => {
    vi.stubGlobal('fetch', vi.fn().mockResolvedValue(new Response('<html>', { status: 200 })));
    await expect(getStatus()).rejects.toMatchObject({ status: 200, message: 'bad response' });
  });

  it('reports a 503 with Retry-After as an ordinary ApiError', async () => {
    const f = vi.fn().mockImplementation(async () => new Response('', { status: 503, headers: { 'Retry-After': '5' } }));
    vi.stubGlobal('fetch', f);
    await expect(getEvents()).rejects.toMatchObject({ name: 'ApiError', status: 503, message: 'HTTP 503' });
    await expect(getReadings()).rejects.toMatchObject({ name: 'ApiError', status: 503 });
  });

  it.each([
    ['succeeded', () => new Response('[]', { status: 200 })],
    ['failed', () => new Response('', { status: 503 })],
  ])('asks for events only once a readings request has %s', async (_name, reply) => {
    let settle!: (r: Response) => void;
    const f = vi.fn((path: string) =>
      path === '/api/readings' ? new Promise<Response>((r) => (settle = r)) : Promise.resolve(new Response('{"events":[]}', { status: 200 })));
    vi.stubGlobal('fetch', f);
    const readings = getReadings().catch(() => null);
    const events = getEvents();
    await new Promise((r) => setTimeout(r, 0));
    expect(f.mock.calls.map((c) => c[0])).toEqual(['/api/readings']);
    settle(reply());
    await readings;
    await expect(events).resolves.toEqual({ events: [] });
    expect(f).toHaveBeenCalledTimes(2);
  });
});
