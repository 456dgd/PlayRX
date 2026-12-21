let language = 'zh-CN';
let messages = {};
let aliases = new Map();
const missing = new Set();
export const currentLanguage = () => language;

function canonical(source) {
  const order = [];
  const key = source.replace(/\{(\d+)\}/g, (_, number) => {
    if (!order.includes(number)) order.push(number);
    return `{${order.indexOf(number)}}`;
  });
  return {key, order};
}

export async function loadLanguage(code) {
  code = code === 'en' ? 'en' : 'zh-CN';
  const response = await fetch(`/ui/locales/${code}.json`, {cache: 'no-store'});
  if (!response.ok) throw new Error(`Language file: ${response.status}`);
  const catalog = JSON.parse((await response.text()).replace(/^\uFEFF/, ''));
  if (!catalog.messages || typeof catalog.messages !== 'object' || Array.isArray(catalog.messages) ||
      Object.values(catalog.messages).some(value => typeof value !== 'string')) throw new Error('Invalid language catalog');
  const nextAliases = new Map();
  for (const [source, translation] of Object.entries(catalog.messages)) {
    const {key, order} = canonical(source.trim().replace(/\s+/g, ' '));
    nextAliases.set(key, translation.replace(/\{(\d+)\}/g, (_, number) => `{${order.indexOf(number)}}`));
  }
  language = code;
  messages = catalog.messages;
  aliases = nextAliases;
  missing.clear();
  document.documentElement.lang = code;
  return catalog;
}

export function t(source, values = []) {
  source = String(source ?? '');
  let translated = Object.hasOwn(messages, source) ? messages[source] : undefined;
  let bindings = values;
  if (translated === undefined) {
    const normalized = source.trim().replace(/\s+/g, ' ');
    const {key, order} = canonical(normalized);
    const alias = aliases.get(key);
    if (alias !== undefined) {
      translated = (source.match(/^\s*/)?.[0] || '') + alias + (source.match(/\s*$/)?.[0] || '');
      bindings = order.map(number => values[Number(number)]);
    }
  }
  if (translated === undefined) {
    translated = source;
    if (language !== 'en' && /[A-Za-z]{3}/.test(source)) missing.add(source);
  }
  return translated.replace(/\{(\d+)\}/g, (token, index) => bindings[index] === undefined ? token : String(bindings[index]));
}

export function html(strings, ...values) {
  const markers = values.map((value, index) => `{${index}}`);
  const segment = source => {
    const translated = t(source, markers);
    if (translated === source) return source;
    return translated.replace(/[&<>"']/g, character => ({'&':'&amp;', '<':'&lt;', '>':'&gt;', '"':'&quot;', "'":'&#39;'}[character]));
  };
  let source = strings.map((part, index) => part + (index < values.length ? `{${index}}` : '')).join('');
  source = source.replace(/(^|>)([^<]*)(?=<|$)|\b(title|placeholder|aria-label)="([^"]*)"/g, (match, bracket, content, attribute, value) => {
    if (attribute) return `${attribute}="${segment(value)}"`;
    return bracket + segment(content);
  });
  return source.replace(/\{(\d+)\}/g, (token, index) => index < values.length ? String(values[index] ?? '') : token);
}

export const markup = source => html([source]);
export function translateShell(root = document.body) {
  const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
  while (walker.nextNode()) {
    const node = walker.currentNode;
    if (!node.parentElement.closest('script, style')) node.textContent = t(node.textContent);
  }
  root.querySelectorAll('[title], [placeholder], [aria-label]').forEach(element => {
    for (const attribute of ['title', 'placeholder', 'aria-label']) {
      if (element.hasAttribute(attribute)) element.setAttribute(attribute, t(element.getAttribute(attribute)));
    }
  });
  document.body.style.visibility = 'visible';
}

export async function initLanguage() {
  let code = 'zh-CN';
  try {
    const settings = await fetch('/api/settings', {cache: 'no-store'}).then(response => response.json());
    code = settings.language || code;
  } catch { /* The receiver may still be starting. */ }
  try { await loadLanguage(code); }
  catch (error) {
    console.error(error);
    document.documentElement.lang = 'en';
  }
}

export function diagnostic(source) {
  if (!source) return source;
  const encoderError = /^(.+) failed \((0x[\da-fA-F]+)\)$/.exec(source);
  if (encoderError) return t('{0} failed ({1})', [t(encoderError[1]), encoderError[2]]);
  for (const [pattern, key] of [
    [/^can't find (.+)$/, "can't find {0}"],
    [/^no answer from (.+):(\d+)( \(.*\))?$/, 'no answer from {0}:{1}'],
    [/^the node said (\d+)$/, 'node said {0}'],
    [/^cannot find (.+)$/, "can't find {0}"],
    [/^nothing listening on (.+)$/, 'nothing listening on {0}'],
    [/^the server refused \((.+)\)$/, 'the server refused ({0})'],
    [/^no answer from the server \(waiting for (.+)\)$/, 'no answer from the server (waiting for {0})'],
    [/^Waiting for its chosen adapter "(.+)" \(not plugged in, or in another USB port\)\. Or set Adapter to Auto\.$/, 'Waiting for adapter {0}. Check its USB port or select Auto.'],
    [/^Waiting for its chosen adapter "(.+)" to be free\.$/, 'Waiting for adapter {0} to be free.'],
  ]) {
    const match = pattern.exec(source);
    if (match) return t(key, match.slice(1));
  }
  const adapter = /^(?:pilot|slot) (\d+)$/.exec(source);
  if (adapter) return t('Slot {0}', [adapter[1]]);
  return t(source);
}

if (typeof window !== 'undefined') window.playrxMissingTranslations = () => [...missing];
