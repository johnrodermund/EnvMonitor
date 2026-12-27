import { useContext, useEffect, useRef } from 'preact/hooks';
import { getEvents } from './api';
import { eventsChanged, eventsHaveRev } from './logic/polling';
import { StatusContext } from './status-context';
import { usePoll } from './usePoll';

/** The events list, fetched again only when the status says it changed; polled every 60 s on firmware that doesn't say. */
export function useEvents() {
  const { data: status } = useContext(StatusContext);
  const hasRev = eventsHaveRev(status);
  const poll = usePoll(getEvents, hasRev ? 600000 : 60000, hasRev);
  const seen = useRef(status);
  useEffect(() => {
    const changed = eventsChanged(seen.current, status);
    seen.current = status;
    if (changed) poll.refresh();
  }, [status]);
  return poll;
}
