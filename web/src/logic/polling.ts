import type { StatusJson } from '../types';

const MAX_BACKOFF_MS = 60000;

/** Wait before the next poll: doubled per consecutive failure up to 60 s, never below an interval already longer. */
export function pollDelay(intervalMs: number, failures: number): number {
  return Math.min(intervalMs * 2 ** failures, Math.max(MAX_BACKOFF_MS, intervalMs));
}

/** Fast while the device is busy, but not while it isn't answering. */
export function statusPollMs(status: StatusJson | null, error: Error | null): number {
  return status?.cycle.state === 'busy' && !error ? 2000 : 15000;
}

/** Whether the firmware reports when the events list changes. */
export function eventsHaveRev(status: StatusJson | null): boolean {
  return status?.events?.rev !== undefined;
}

function rebooted(prev: StatusJson, next: StatusJson): boolean {
  if (prev.boot_count !== undefined && next.boot_count !== undefined && prev.boot_count !== next.boot_count) return true;
  return prev.uptime_s !== null && next.uptime_s !== null && next.uptime_s < prev.uptime_s;
}

/** Whether the events list needs fetching again. The first status arrives beside the first list, so it doesn't count. */
export function eventsChanged(prev: StatusJson | null, next: StatusJson | null): boolean {
  if (!prev || !next || !eventsHaveRev(next)) return false;
  return prev.events?.rev !== next.events?.rev || rebooted(prev, next);
}
