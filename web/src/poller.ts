import type { ApiError as ApiErrorType } from './api';
import { ApiError } from './api';
import { pollDelay } from './logic/polling';

export interface PollState<T> {
  data: T | null;
  error: ApiErrorType | null;
  at: number | null;
}

export interface Visibility {
  hidden(): boolean;
  /** Returns the function that removes the listener. */
  subscribe(cb: () => void): () => void;
}

export interface Poller {
  refresh(): void;
  /** Changes the interval in place; the running request, last data and backoff carry on. */
  configure(intervalMs: number, onDemand?: boolean): void;
  stop(): void;
}

const pageVisibility: Visibility = {
  hidden: () => typeof document !== 'undefined' && document.hidden,
  subscribe: (cb) => {
    if (typeof document === 'undefined') return () => {};
    document.addEventListener('visibilitychange', cb);
    return () => document.removeEventListener('visibilitychange', cb);
  },
};

const ON_DEMAND_RETRY_MS = 60000;

/**
 * Polls while the tab is visible, one request at a time.
 *
 * onDemand is for large replies whose changes the caller learns from the status and fetches with refresh(); the
 * interval is only a fallback. Such a poller doesn't poll on every return to the tab, only when overdue, and it retries
 * a failure after 60 s rather than the long interval.
 */
export function createPoller<T>(
  fn: () => Promise<T>,
  intervalMs: number,
  onUpdate: (s: PollState<T>) => void,
  { visibility = pageVisibility, onDemand = false }: { visibility?: Visibility; onDemand?: boolean } = {},
): Poller {
  let stopped = false;
  let running = false;
  let wanted = true;
  let failures = 0;
  let finishedAt = 0;
  let timer: ReturnType<typeof setTimeout> | undefined;
  const state: PollState<T> = { data: null, error: null, at: null };

  const clear = () => {
    if (timer !== undefined) clearTimeout(timer);
    timer = undefined;
  };

  const schedule = () => {
    clear();
    if (stopped || running || visibility.hidden()) return;
    const delay = pollDelay(onDemand && failures ? ON_DEMAND_RETRY_MS : intervalMs, failures);
    timer = setTimeout(run, Math.min(delay, Math.max(0, finishedAt + delay - Date.now())));
  };

  const run = async () => {
    // A poll wanted now waits for the running request, or for the tab to be visible
    if (stopped || running || visibility.hidden()) return;
    clear();
    running = true;
    wanted = false;
    try {
      const d = await fn();
      state.data = d;
      state.error = null;
      state.at = Date.now();
      failures = 0;
    } catch (e) {
      state.error = e instanceof ApiError ? e : new ApiError(0, e instanceof Error ? e.message : 'error');
      failures++;
    }
    running = false;
    finishedAt = Date.now();
    if (stopped) return;
    onUpdate({ ...state });
    if (wanted) run();
    else schedule();
  };

  const unsubscribe = visibility.subscribe(() => {
    if (visibility.hidden()) clear();
    else if (wanted || !onDemand) run();
    else schedule();
  });
  run();

  return {
    refresh: () => {
      wanted = true;
      run();
    },
    configure: (ms, demand = false) => {
      if (ms === intervalMs && demand === onDemand) return;
      intervalMs = ms;
      onDemand = demand;
      if (!wanted) schedule();
    },
    stop: () => {
      stopped = true;
      clear();
      unsubscribe();
    },
  };
}
