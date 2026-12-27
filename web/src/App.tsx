import type { ComponentType } from 'preact';
import { useEffect, useState } from 'preact/hooks';
import { getSettings, getStatus } from './api';
import { AppearanceContext } from './appearance-context';
import { DEFAULT_APPEARANCE, appearanceFrom, applyToRoot, cacheAppearance, cachedAppearance, type Appearance } from './logic/appearance';
import { statusPollMs } from './logic/polling';
import { StatusContext } from './status-context';
import { usePoll } from './usePoll';
import { AppearanceScreen } from './screens/Appearance';
import { Calibrate } from './screens/Calibrate';
import { Charts } from './screens/Charts';
import { Dashboard } from './screens/Dashboard';
import { Diagnostics } from './screens/Diagnostics';
import { Events } from './screens/Events';
import { Measure } from './screens/Measure';
import { Settings } from './screens/Settings';

const ROUTES: { path: string; label: string; view: ComponentType }[] = [
  { path: '/', label: 'Dashboard', view: Dashboard },
  { path: '/charts', label: 'Charts', view: Charts },
  { path: '/events', label: 'Events', view: Events },
  { path: '/measure', label: 'Measure', view: Measure },
  { path: '/calibrate', label: 'Calibrate', view: Calibrate },
  { path: '/settings', label: 'Settings', view: Settings },
  { path: '/appearance', label: 'Appearance', view: AppearanceScreen },
  { path: '/diag', label: 'Diagnostics', view: Diagnostics },
];

function currentPath(): string {
  const p = location.hash.replace(/^#/, '') || '/';
  return ROUTES.some((r) => r.path === p) ? p : '/';
}

export function App() {
  const [path, setPath] = useState(currentPath());
  useEffect(() => {
    const on = () => setPath(currentPath());
    window.addEventListener('hashchange', on);
    return () => window.removeEventListener('hashchange', on);
  }, []);
  // On a phone the nav is one scrolling row; keep the open tab in view
  useEffect(() => {
    document.querySelector('.nav a.active')?.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  }, [path]);

  // The device's copy wins; the browser's cached copy only avoids a flash of the default look
  const [appearance, setAppearance] = useState<Appearance>(() => cachedAppearance() ?? DEFAULT_APPEARANCE);
  useEffect(() => {
    getSettings().then(
      (s) => setAppearance(appearanceFrom(s as unknown as Record<string, unknown>)),
      () => {},
    );
  }, []);
  useEffect(() => {
    applyToRoot(appearance);
    cacheAppearance(appearance);
  }, [appearance]);

  const [pollMs, setPollMs] = useState(statusPollMs(null, null));
  const status = usePoll(getStatus, pollMs);
  const wantedMs = statusPollMs(status.data, status.error);
  useEffect(() => setPollMs(wantedMs), [wantedMs]);

  const View = (ROUTES.find((r) => r.path === path) ?? ROUTES[0]).view;
  return (
    <AppearanceContext.Provider value={{ appearance, setAppearance }}>
      <StatusContext.Provider value={status}>
        <div class="shell">
          <nav class="nav" aria-label="Main">
            {ROUTES.map((r) => (
              <a key={r.path} href={`#${r.path}`} class={r.path === path ? 'active' : ''} aria-current={r.path === path ? 'page' : undefined}>
                {r.label}
              </a>
            ))}
          </nav>
          <main class="main">
            {status.error && (
              <div class="banner" role="alert">
                Device not responding, retrying
              </div>
            )}
            <View />
          </main>
        </div>
      </StatusContext.Provider>
    </AppearanceContext.Provider>
  );
}
