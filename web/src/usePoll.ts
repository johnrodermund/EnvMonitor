import { useCallback, useEffect, useRef, useState } from 'preact/hooks';
import type { ApiError } from './api';
import { createPoller, type Poller } from './poller';

/** onDemand: see createPoller. */
export function usePoll<T>(fn: () => Promise<T>, intervalMs: number, onDemand = false) {
  const [state, setState] = useState<{ data: T | null; error: ApiError | null; at: number | null }>({
    data: null,
    error: null,
    at: null,
  });
  const fnRef = useRef(fn);
  fnRef.current = fn;
  const pollerRef = useRef<Poller | null>(null);

  useEffect(() => {
    const p = createPoller(() => fnRef.current(), intervalMs, setState, { onDemand });
    pollerRef.current = p;
    return () => p.stop();
  }, []);

  // One poller for the hook's lifetime: restarting it for a new interval would forget the backoff and overlap requests
  useEffect(() => pollerRef.current?.configure(intervalMs, onDemand), [intervalMs, onDemand]);

  const refresh = useCallback(() => pollerRef.current?.refresh(), []);
  return { ...state, refresh };
}
