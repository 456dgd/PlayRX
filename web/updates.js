import {t, html} from './i18n.js';

// Only the main UI checks this fork. Never follow a URL supplied by a release.
const endpoint = 'https://api.github.com/repos/456dgd/PlayRX/releases/latest';
const releases = 'https://github.com/456dgd/PlayRX/releases';
const day = 24 * 60 * 60 * 1000;
const key = 'playrx.456dgd.updates.';
const versionPattern = /^\d{1,8}(?:\.\d{1,8}){3}$/;
let current = '', latest = '', checked = 0, ignored = '', failure = '';
let auto = true, eligible = false, busy = false, showNotes = false, renderCard = null;

function load(name) {
  try { return localStorage.getItem(key + name) || ''; } catch { return ''; }
}
function save(name, value) {
  try { localStorage.setItem(key + name, value); } catch { /* session only */ }
}
function newer(a, b) {
  if (!versionPattern.test(a) || !versionPattern.test(b)) return false;
  const installed = b.split('.').map(Number);
  for (const [i, n] of a.split('.').map(Number).entries()) {
    if (n !== installed[i]) return n > installed[i];
  }
  return false;
}

function render() {
  const badge = document.getElementById('update-badge');
  const available = newer(latest, current) && latest !== ignored;
  document.getElementById('release-notes').classList.toggle('hidden', !showNotes || available);
  badge.classList.toggle('hidden', !available);
  badge.textContent = available ? t('New version v{0}', [latest]) : '';
  renderCard?.();
}

async function check(manual = false) {
  if (busy || !current) return;
  const attempted = Number(load('attempt'));
  const last = Math.max(checked, attempted <= Date.now() ? attempted : 0);
  if (!manual && (!auto || !eligible || document.hidden || Date.now() - last < day)) return;
  save('attempt', Date.now());
  busy = true;
  failure = '';
  render();
  const abort = new AbortController();
  const timer = setTimeout(() => abort.abort(), 8000);
  try {
    const response = await fetch(endpoint, {
      signal:abort.signal, cache:'no-store', credentials:'omit', referrerPolicy:'no-referrer', redirect:'error'
    });
    let version = '';
    if (response.status !== 404) {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      const release = await response.json();
      const tag = release.tag_name;
      if (typeof tag !== 'string') throw new Error('Missing release tag');
      if (!release.draft && !release.prerelease && !tag.includes('-')) {
        version = tag.replace(/^v/, '');
        if (!versionPattern.test(version)) throw new Error('Invalid release tag');
      }
    }
    latest = version;
    checked = Date.now();
    save('last', JSON.stringify({checked, latest}));
  } catch {
    // Leave a previously verified update available if connectivity is lost.
    failure = t('Could not check for updates. Check your connection or open GitHub Releases.');
  } finally {
    clearTimeout(timer);
    busy = false;
    render();
  }
}

export function initUpdates(state) {
  if (current || state?.edition !== 'rx' || !versionPattern.test(state.version)) return;
  current = state.version;
  eligible = !state.sim && ['127.0.0.1','localhost','[::1]'].includes(location.hostname);
  auto = load('auto') !== 'off';
  ignored = load('ignored');
  try {
    const saved = JSON.parse(load('last') || '{}');
    if (Number.isFinite(saved.checked) && saved.checked > 0 && saved.checked <= Date.now() &&
        typeof saved.latest === 'string' && (saved.latest === '' || versionPattern.test(saved.latest))) {
      latest = saved.latest;
      checked = saved.checked;
    }
  } catch { /* ignore incomplete browser data */ }
  // A one-time, non-modal link also works on an offline first launch.
  showNotes = eligible && load('opened') !== current && location.hash !== '#/settings/updates';
  if (eligible) save('opened', current);
  render();
  if (eligible) {
    // A cache hit and a disabled switch both cost zero network requests.
    check();
    setInterval(() => check(), 60 * 60 * 1000);
  }
}

export function mountUpdates(card) {
  card.innerHTML = html`
    <div class="card-h"><h3>Version and updates</h3><div class="spacer"></div>
      <span class="mono" id="update-version"></span></div>
    <div class="card-b stack">
      <div class="row" style="flex-wrap:wrap">
        <button class="btn btn-primary" id="update-check">Check for updates</button>
        <a class="btn" id="update-link" target="_blank" rel="noopener noreferrer">GitHub Releases</a>
        <button class="btn btn-ghost hidden" id="update-ignore">Skip this version</button>
      </div>
      <div id="update-status" role="status"></div>
      <div class="hint" id="update-time"></div>
      <div class="setting"><div><div class="setting-t">Check automatically</div>
        <div class="setting-d">Check the latest stable release of 456dgd/PlayRX on GitHub once a day in this browser. Downloads and installation are manual.</div>
        <div class="setting-d" id="update-local"></div></div>
        <input class="switch" id="update-auto" aria-label="Check automatically" type="checkbox"></div>
      <div class="setting-t">What's new in this build</div>
      <div class="setting-d">HDZero recovery and offline demo, USB-TTL ELRS stick overlays and binding, a per-feed frame rate limit, and exportable diagnostic logs.</div>
    </div>`;
  const find = name => card.querySelector('#update-' + name);
  const link = find('link'), toggle = find('auto'), skip = find('ignore'), button = find('check');
  link.onclick = event => {
    if (!window.arxOpenExternal) return;
    event.preventDefault();
    window.arxOpenExternal(link.href);
  };
  button.onclick = () => check(true);
  toggle.onchange = () => {
    auto = toggle.checked;
    save('auto', auto ? 'on' : 'off');
    if (auto) check();
  };
  skip.onclick = () => {
    ignored = latest;
    save('ignored', latest);
    render();
  };
  const draw = () => {
    const available = newer(latest, current);
    find('version').textContent = 'Play RX v' + current;
    button.disabled = busy || !current;
    toggle.checked = eligible && auto;
    toggle.disabled = !eligible;
    find('local').textContent = eligible ? '' : t('Simulators and remote viewers only check manually.');
    skip.classList.toggle('hidden', !available || latest === ignored);
    link.href = available ? releases + '/tag/v' + latest : releases;
    link.textContent = available ? t('View v{0} and download', [latest]) : t('GitHub Releases');
    const status = find('status');
    status.textContent = busy ? t('Checking for updates…') : failure ||
      (available ? t(latest === ignored ? 'Skipped v{0}. You can still download it.' : 'New version v{0}', [latest])
       : !checked ? t('No checks yet.') : !latest ? t('No stable release found.') : t('You are up to date.'));
    status.className = failure ? 'warn-t' : available && ignored !== latest ? 'ok-t' : 'muted';
    find('time').textContent = checked ? t('Last successful check {0}', [new Date(checked).toLocaleString(document.documentElement.lang)]) : '';
  };
  renderCard = draw;
  draw();
  return {
    seen() {
      showNotes = false;
      document.getElementById('release-notes').classList.add('hidden');
    },
    close() { if (renderCard === draw) renderCard = null; }
  };
}
