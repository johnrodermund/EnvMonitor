import { describe, expect, it } from 'vitest';
import { eventsChanged, eventsHaveRev, pollDelay, statusPollMs } from './polling';
import type { StatusJson } from '../types';

function st(p: { rev?: number; uptime?: number | null; boot?: number; state?: string }): StatusJson {
  return {
    uptime_s: p.uptime === undefined ? 500 : p.uptime,
    boot_count: p.boot,
    cycle: { state: p.state ?? 'idle' },
    events: { count: 1, rev: p.rev },
  } as unknown as StatusJson;
}

describe('pollDelay', () => {
  it('doubles for each failure up to 60 s', () => {
    expect([0, 1, 2, 3, 50].map((n) => pollDelay(15000, n))).toEqual([15000, 30000, 60000, 60000, 60000]);
  });
  it('is never shorter than an interval already above 60 s', () => {
    expect([0, 1, 5].map((n) => pollDelay(600000, n))).toEqual([600000, 600000, 600000]);
  });
});

describe('statusPollMs', () => {
  it('is fast only while busy and answering', () => {
    expect(statusPollMs(st({ state: 'busy' }), null)).toBe(2000);
    expect(statusPollMs(st({ state: 'busy' }), new Error('timed out'))).toBe(15000);
    expect(statusPollMs(st({ state: 'idle' }), null)).toBe(15000);
    expect(statusPollMs(null, null)).toBe(15000);
  });
});

describe('eventsChanged', () => {
  it('follows rev', () => {
    expect(eventsChanged(st({ rev: 3 }), st({ rev: 3 }))).toBe(false);
    expect(eventsChanged(st({ rev: 3 }), st({ rev: 4 }))).toBe(true);
  });
  it('treats a reboot as a change even when rev is the same', () => {
    expect(eventsChanged(st({ rev: 0, uptime: 500 }), st({ rev: 0, uptime: 5 }))).toBe(true);
    // Hidden for longer than the old uptime: only the boot count shows it
    expect(eventsChanged(st({ rev: 0, uptime: 50, boot: 7 }), st({ rev: 0, uptime: 900, boot: 8 }))).toBe(true);
  });
  it('does not refetch for the first status, which arrives beside the first list', () => {
    expect(eventsChanged(null, st({ rev: 3 }))).toBe(false);
  });
  it('refetches when an update to newer firmware adds rev', () => {
    expect(eventsChanged(st({ uptime: 500 }), st({ rev: 0, uptime: 5 }))).toBe(true);
  });
  it('leaves firmware without rev to its 60 s poll', () => {
    expect(eventsHaveRev(st({}))).toBe(false);
    expect(eventsHaveRev(null)).toBe(false);
    expect(eventsHaveRev(st({ rev: 0 }))).toBe(true);
    expect(eventsChanged(st({ uptime: 500 }), st({ uptime: 5 }))).toBe(false);
  });
  it('ignores an unknown uptime', () => {
    expect(eventsChanged(st({ rev: 1, uptime: 500 }), st({ rev: 1, uptime: null }))).toBe(false);
  });
});
