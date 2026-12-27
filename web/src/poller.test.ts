import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { ApiError } from './api';
import { createPoller } from './poller';

beforeEach(() => vi.useFakeTimers());
afterEach(() => vi.useRealTimers());

const flush = () => vi.advanceTimersByTimeAsync(0);

describe('createPoller', () => {
  it('polls immediately, then every interval', async () => {
    const fn = vi.fn().mockResolvedValue(1);
    const onUpdate = vi.fn();
    const p = createPoller(fn, 1000, onUpdate);
    expect(fn).toHaveBeenCalledTimes(1);
    await flush();
    expect(onUpdate).toHaveBeenLastCalledWith(expect.objectContaining({ data: 1, error: null }));
    await vi.advanceTimersByTimeAsync(1000);
    expect(fn).toHaveBeenCalledTimes(2);
    p.stop();
  });

  it('keeps the last good data when a poll fails', async () => {
    const fn = vi.fn().mockResolvedValueOnce('ok').mockRejectedValueOnce(new ApiError(503, 'offline'));
    const onUpdate = vi.fn();
    const p = createPoller(fn, 1000, onUpdate);
    await flush();
    await vi.advanceTimersByTimeAsync(1000);
    const last = onUpdate.mock.calls[onUpdate.mock.calls.length - 1][0];
    expect(last.data).toBe('ok');
    expect(last.error).toMatchObject({ status: 503 });
    expect(last.at).not.toBeNull();
    p.stop();
  });

  it('stop cancels the timer and ignores a late resolve', async () => {
    let resolve!: (v: number) => void;
    const fn = vi.fn().mockReturnValue(new Promise<number>((r) => (resolve = r)));
    const onUpdate = vi.fn();
    const p = createPoller(fn, 1000, onUpdate);
    p.stop();
    resolve(5);
    await flush();
    await vi.advanceTimersByTimeAsync(5000);
    expect(onUpdate).not.toHaveBeenCalled();
    expect(fn).toHaveBeenCalledTimes(1);
  });

  it('stop after a success leaves no timer', async () => {
    const fn = vi.fn().mockResolvedValue(1);
    const p = createPoller(fn, 1000, vi.fn());
    await flush();
    p.stop();
    await vi.advanceTimersByTimeAsync(5000);
    expect(fn).toHaveBeenCalledTimes(1);
  });

  it('refresh polls now and does not double-schedule', async () => {
    const fn = vi.fn().mockResolvedValue(1);
    const p = createPoller(fn, 1000, vi.fn());
    await flush();
    await vi.advanceTimersByTimeAsync(600);
    p.refresh();
    expect(fn).toHaveBeenCalledTimes(2);
    await flush();
    await vi.advanceTimersByTimeAsync(999);
    expect(fn).toHaveBeenCalledTimes(2);
    await vi.advanceTimersByTimeAsync(1);
    expect(fn).toHaveBeenCalledTimes(3);
    await vi.advanceTimersByTimeAsync(1000);
    expect(fn).toHaveBeenCalledTimes(4);
    p.stop();
  });

  it('backs off while polls fail and returns to the interval on success', async () => {
    const fn = vi.fn().mockRejectedValue(new ApiError(503, 'short of memory'));
    const p = createPoller(fn, 15000, vi.fn());
    await flush();
    await vi.advanceTimersByTimeAsync(29999);
    expect(fn).toHaveBeenCalledTimes(1);
    await vi.advanceTimersByTimeAsync(1);
    expect(fn).toHaveBeenCalledTimes(2);
    await vi.advanceTimersByTimeAsync(59999);
    expect(fn).toHaveBeenCalledTimes(2);
    fn.mockResolvedValue(1);
    await vi.advanceTimersByTimeAsync(1);
    expect(fn).toHaveBeenCalledTimes(3);
    await vi.advanceTimersByTimeAsync(15000);
    expect(fn).toHaveBeenCalledTimes(4);
    p.stop();
  });

  it('refreshes during a request run once, after it finishes', async () => {
    const resolvers: ((v: number) => void)[] = [];
    const fn = vi.fn(() => new Promise<number>((r) => resolvers.push(r)));
    const onUpdate = vi.fn();
    const p = createPoller(fn, 1000, onUpdate);
    p.refresh();
    p.refresh();
    expect(fn).toHaveBeenCalledTimes(1);
    resolvers[0](1);
    await flush();
    expect(fn).toHaveBeenCalledTimes(2);
    resolvers[1](2);
    await flush();
    expect(onUpdate).toHaveBeenLastCalledWith(expect.objectContaining({ data: 2 }));
    await vi.advanceTimersByTimeAsync(999);
    expect(fn).toHaveBeenCalledTimes(2);
    p.stop();
  });

  it('configure changes the interval without an extra or overlapping request', async () => {
    const fn = vi.fn().mockResolvedValue(1);
    const p = createPoller(fn, 15000, vi.fn());
    p.configure(2000);
    expect(fn).toHaveBeenCalledTimes(1);
    await flush();
    await vi.advanceTimersByTimeAsync(2000);
    expect(fn).toHaveBeenCalledTimes(2);
    await vi.advanceTimersByTimeAsync(500);
    p.configure(15000);
    await vi.advanceTimersByTimeAsync(14499);
    expect(fn).toHaveBeenCalledTimes(2);
    await vi.advanceTimersByTimeAsync(1);
    expect(fn).toHaveBeenCalledTimes(3);
    p.stop();
  });

  it('configure keeps the backoff', async () => {
    const fn = vi.fn().mockRejectedValue(new ApiError(0, 'timed out'));
    const p = createPoller(fn, 2000, vi.fn());
    await flush();
    p.configure(15000);
    await vi.advanceTimersByTimeAsync(29999);
    expect(fn).toHaveBeenCalledTimes(1);
    await vi.advanceTimersByTimeAsync(1);
    expect(fn).toHaveBeenCalledTimes(2);
    p.stop();
  });
});

function fakeVisibility(hidden = false) {
  const subs = new Set<() => void>();
  return {
    hidden: () => hidden,
    subscribe: (cb: () => void) => {
      subs.add(cb);
      return () => void subs.delete(cb);
    },
    set: (h: boolean) => {
      hidden = h;
      subs.forEach((cb) => cb());
    },
    subs,
  };
}

describe('createPoller while the tab is hidden', () => {
  it('stops polling, then polls once when visible again', async () => {
    const v = fakeVisibility();
    const fn = vi.fn().mockResolvedValue(1);
    const p = createPoller(fn, 1000, vi.fn(), { visibility: v });
    await flush();
    v.set(true);
    await vi.advanceTimersByTimeAsync(10000);
    expect(fn).toHaveBeenCalledTimes(1);
    v.set(false);
    expect(fn).toHaveBeenCalledTimes(2);
    await flush();
    await vi.advanceTimersByTimeAsync(1000);
    expect(fn).toHaveBeenCalledTimes(3);
    p.stop();
  });

  it('does not schedule after a request that finishes while hidden', async () => {
    const v = fakeVisibility();
    const fn = vi.fn().mockResolvedValue(1);
    const p = createPoller(fn, 1000, vi.fn(), { visibility: v });
    v.set(true);
    await vi.advanceTimersByTimeAsync(10000);
    expect(fn).toHaveBeenCalledTimes(1);
    p.stop();
  });

  it('holds the first poll and refreshes until visible', async () => {
    const v = fakeVisibility(true);
    const fn = vi.fn().mockResolvedValue(1);
    const p = createPoller(fn, 1000, vi.fn(), { visibility: v });
    p.refresh();
    expect(fn).not.toHaveBeenCalled();
    v.set(false);
    await flush();
    expect(fn).toHaveBeenCalledTimes(1);
    p.stop();
  });

  it('stop removes the listener', () => {
    const v = fakeVisibility();
    const p = createPoller(vi.fn().mockResolvedValue(1), 1000, vi.fn(), { visibility: v });
    expect(v.subs.size).toBe(1);
    p.stop();
    expect(v.subs.size).toBe(0);
  });
});

describe('createPoller on demand', () => {
  it('polls on return only when overdue or refreshed meanwhile', async () => {
    const v = fakeVisibility();
    const fn = vi.fn().mockResolvedValue(1);
    const p = createPoller(fn, 600000, vi.fn(), { visibility: v, onDemand: true });
    await flush();
    v.set(true);
    await vi.advanceTimersByTimeAsync(5000);
    v.set(false);
    await flush();
    expect(fn).toHaveBeenCalledTimes(1);
    v.set(true);
    p.refresh();
    v.set(false);
    await flush();
    expect(fn).toHaveBeenCalledTimes(2);
    v.set(true);
    await vi.advanceTimersByTimeAsync(700000);
    v.set(false);
    await flush();
    expect(fn).toHaveBeenCalledTimes(3);
    p.stop();
  });

  it('retries a failure after 60 s instead of the long interval', async () => {
    const fn = vi.fn().mockRejectedValueOnce(new ApiError(503, 'short of memory')).mockResolvedValue(1);
    const p = createPoller(fn, 600000, vi.fn(), { onDemand: true });
    await flush();
    await vi.advanceTimersByTimeAsync(60000);
    expect(fn).toHaveBeenCalledTimes(2);
    await vi.advanceTimersByTimeAsync(599999);
    expect(fn).toHaveBeenCalledTimes(2);
    p.stop();
  });
});
