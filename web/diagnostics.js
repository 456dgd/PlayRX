import {$, get, esc, every, toast} from './arx.js';
import {currentLanguage, t, html} from './i18n.js';

// Translate the engine's fixed messages, preserving device names, frequencies,
// USB driver errors and the original line for support. Never translate user input.
const threadNames = new Map(Object.entries({
  'video to app':'界面视频输出', 'video to OBS':'OBS 视频输出', 'video MJPEG':'MJPEG 视频输出',
  'web server':'网页服务', 'web requests':'网页请求', 'live events':'实时事件', 'feed node out':'视频节点输出',
  'low latency window':'低延迟窗口', 'USB video capture':'USB 视频采集', 'ELRS OSD':'ELRS 摇杆',
  'window + engine':'主窗口与接收引擎', window:'主窗口', engine:'接收引擎',
  'hdz equalize':'HDZero 均衡与解码', 'hdz decode':'HDZero 解码', 'hdz front end':'HDZero 同步',
  dsp:'数字信号处理', demod:'解调', decode:'解码', usb:'USB 接收'
}));
export const threadName = name => currentLanguage() === 'zh-CN' ? threadNames.get(name) || name : name;
const messages = [
  [/^Play RX (\S+) (\(simulated\))?: data in (.*)$/, (_, v, sim, path) => `Play RX ${v}${sim ? '（模拟器）' : ''} · 数据目录 ${path}`],
  [/^UI and OBS feeds: (.+)  \(web files: (.*)\)$/, '界面和 OBS 地址 $1 · 网页目录 $2'],
  [/^virtual cameras: none$/, '虚拟摄像头已关闭'],
  [/^virtual cameras: PlayLeagueCam.dll not found beside the app$/, '程序目录中未找到虚拟摄像头组件 PlayLeagueCam.dll'],
  [/^virtual cameras: (.*)$/, '虚拟摄像头 · $1'],
  [/^sim: (\d+) adapters, (\d+) transmitter recording\(s\)$/, '模拟器已载入 $1 个适配器、$2 段信号录制'],
  [/^sim: (.+)$/, '模拟器 · $1'],
  [/^adapters: (\d+) found \((.*)\)$/, '发现 $1 个适配器（$2）'],
  [/^adapters: none found$/, '未发现图传适配器。HDZero 需要 USB 3 接口和兼容网卡，串口摇杆可单独使用。'],
  [/^slot (\d+): spare, warming adapter (.+)$/, '槽位 $1 正在预热备用适配器 $2'],
  [/^slot (\d+): takes the warm adapter (.+) of spare slot (\d+)$/, '槽位 $1 接管备用槽位 $3 的适配器 $2'],
  [/^pilot (\d+) added: (.*) on (.+) MHz$/, '已添加视频源 $1「$2」，频率 $3 MHz'],
  [/^pilot (\d+) removed .*$/, '已移除视频源 $1，适配器保持预热'],
  [/^pilot (\d+): (HDZero|analog) video on (.*)$/, (_, n, kind, ch) => `视频源 ${n} 已切换至 ${kind === 'analog' ? '模拟图传' : kind} · ${ch}`],
  [/^pilot (\d+): (.+) MHz is not a Raceband channel; HDZero slot moved to (.+) MHz$/, '视频源 $1 的 $2 MHz 不在 Raceband 内，HDZero 已调至 $3 MHz'],
  [/^pilot (\d+) \((.*)\): (?:its chosen )?adapter (.+)$/, '视频源 $1「$2」使用适配器 $3'],
  [/^pilot (\d+): adapter (.*) (lost|error), releasing it$/, '视频源 $1 的适配器 $2 已掉线或异常，正在释放并重新检测'],
  [/^pilot (\d+): could not open adapter (.+): (.*)$/, '视频源 $1 无法打开适配器 $2 · $3'],
  [/^pilot (\d+): video from (.+)$/, '视频源 $1 的画面来自 $2'],
  [/^pilot (\d+): (?:auto )?gain (?:-> )?(.+)$/, '视频源 $1 增益 $2'],
  [/^pilot (\d+): picture (.+)$/, '视频源 $1 画面比例 $2'],
  [/^pilot (\d+): adapter (.+)$/, '视频源 $1 适配器 $2'],
  [/^radio: opening adapter (.+)$/, '正在打开适配器 $1'],
  [/^radio: (.+), USB (\d+), fastest continuous rate (.+) MS\/s$/, '接收器 $1 · USB $2 · 最高连续采样率 $3 MS/s'],
  [/^radio: (.+) thread(?: \d+)? (?:nice -10|QoS user-interactive): (ok|refused)$/, (_, thread, status) => `${threadName(thread)} 线程优先级${status === 'ok' ? '已提高' : '调整被系统拒绝'}`],
  [/^radio: watch (.+) MHz as HDZero at (.+) MS\/s, gain (.+) dB$/, 'HDZero 开始接收 $1 MHz · 采样率 $2 MS/s · 增益 $3 dB'],
  [/^radio: watch (.+) MHz$/, '开始接收模拟图传 $1 MHz'],
  [/^radio: hardware centre (.+) MHz \(pilot (.+) MHz .*$/, '硬件中心频率 $1 MHz · 频道偏移 $2 MHz'],
  [/^radio: video antennas A \+ B combined$/, '图传天线 A、B 合并接收'],
  [/^radio: video antennas A only$/, '使用天线 A 接收图传'],
  [/^radio: HDZero threads started$/, 'HDZero 同步和解码线程已启动'],
  [/^radio: HDZero, carrier at (.+) MHz of the centre (.+) MHz$/, 'HDZero 载波偏移 $1 MHz · 中心频率 $2 MHz'],
  [/^radio: HDZero signal: locked$/, 'HDZero 已锁定信号并解出画面'],
  [/^radio: HDZero signal: searching$/, 'HDZero 未收到新画面，正在重新同步'],
  [/^radio: HDZero gaps: input (\d+) front end (\d+) equalize (\d+)$/, 'HDZero 输入中断 $1 次 · 前端丢弃 $2 块 · 均衡丢弃 $3 批'],
  [/^radio: HDZero stream restarted \(gen (\d+), (.*)\), resynchronizing$/, 'HDZero 数据流已重启（第 $1 次，$2），正在重新同步'],
  [/^hdzero gain: level (.+), (.+) -> (.+) dB$/, 'HDZero 电平 $1 · 自动增益从 $2 调至 $3 dB'],
  [/^radio: receiver stopped: (.*)$/, '接收器停止工作 · $1'],
  [/^radio: closed$/, '接收器已关闭'],
  [/^radio: scan, (\d+) steps$/, '开始扫描，共 $1 步'],
  [/^scan: done, (\d+) .+$/, '扫描结束，发现 $1 个信号'],
  [/^scan: no spare adapter .+$/, '没有可供扫描的空闲适配器'],
  [/^timing only: off .*$/, '已关闭仅计时模式，所有视频源均可接收画面'],
  [/^feed node mode (on|off)(.*)$/, (_, enabled, extra) => `视频节点模式已${enabled === 'on' ? '开启' : '关闭'}${extra}`],
  [/^settings: bands (.*), network access (on|off)$/, (_, bands, on) => `设置已保存 · 频段 ${bands} · 局域网访问${on === 'on' ? '开启' : '关闭'}`],
  [/^low latency: pilot (\d+) \((.*)\)$/, '低延迟窗口显示视频源 $1（$2）'],
  [/^low latency window: open \(.*\)$/, '低延迟窗口已启动'],
  [/^low latency(: off| window: closed)$/, '低延迟窗口已关闭'],
  [/^low latency: OSD unavailable$/, '低延迟窗口无法初始化摇杆显示'],
  [/^low latency window: the graphics device was lost: open low latency again$/, '显卡连接中断，请重新打开低延迟窗口'],
  [/^low latency window: could not create the window$/, '无法创建低延迟窗口'],
  [/^low latency window: could not compile the shaders$/, '无法编译低延迟窗口的着色器'],
  [/^low latency window: no Direct3D 11 device$/, '未检测到支持 Direct3D 11 的显卡'],
  [/^low latency window: (.+)$/, '低延迟窗口 · $1'],
  [/^USB check: (\d+) s, (\d+) adapter\(s\)$/, '开始 USB 检测，时长 $1 秒，共 $2 个适配器'],
  [/^receiver sample rate: (.*)$/, '模拟图传采样率 $1'],
  [/^debug logging on$/, '已开启详细调试日志'],
  [/^debug logging off$/, '已关闭详细调试日志'],
  [/^video frame limit: off$/, '已取消视频帧率限制'],
  [/^video frame limit: (\d+) fps$/, '视频最高帧率已设为 $1 fps'],
  [/^could not save (.*)$/, '无法保存 $1'],
];

function chinese(text) {
  if (text.startsWith('status: watch ')) {
    return text.replace('status: watch ', '接收状态 · ').replace('cpu dsp', 'CPU 数字处理')
      .replace('cpu demod', 'CPU 解调').replaceAll('front end', '前端').replaceAll('equalize', '均衡')
      .replace('dropped usb', '丢弃 USB').replaceAll('decode', '解码').replace('restarts', '重启')
      .replace('locked carrier', '已同步 · 载波').replace('searching carrier', '搜索中 · 载波')
      .replace('clock', '时钟偏差').replace('evm', 'EVM').replace('fps', '帧率')
      .replace('gain', '增益').replace('level', '电平').replace('grey', '黑白').replace('colour', '彩色')
      .replace('lock', '锁定率').replace('acq', '捕获').replace('lost', '丢失').replace('rephase', '重新同步');
  }
  for (const [pattern, replacement] of messages) {
    if (pattern.test(text)) return text.replace(pattern, replacement);
  }
  return text;
}

export function formatLog(line, raw) {
  if (raw || currentLanguage() !== 'zh-CN') return line;
  const [, level, time, message] = /^([DIWE]) (\d\d:\d\d:\d\d\.\d\d\d )?(.*)$/.exec(line) || [];
  return level ? `${time || ''}[${({D:'调试', I:'信息', W:'警告', E:'错误'})[level]}] ${chinese(message)}` : line;
}

export function hdzInfo(p) {
  const h = p.hdz;
  if (!h || p.video || p.timing_only) return '';
  if (p.state === 'no_adapter') return t('HDZero needs a USB 3 adapter. Select R1–R8 manually.');
  if (p.state === 'error') return p.error || t('Adapter error');
  if (!h.msps) return 'HDZero';
  if (!h.usb3 || h.msps !== 40) return t('HDZero requires USB 3 and 40 MS/s. Check the port and cable.');
  const signal = h.sync ? `EVM ${h.evm} dB` : t('Searching for sync');
  return `HDZero · ${signal} · ${t('Gain')} ${h.gain} dB · ${h.msps} MS/s · ${t('Decoded {0} fps', [p.fps])}`;
}

export function diagnostics(el, slots, onState) {
  el.insertAdjacentHTML('beforeend', html`
    <div class="card hidden" id="fps-check"><div class="card-h"><h3>Video frame rates</h3>
      <div class="spacer"></div><a href="#/settings/picture" class="btn btn-sm">Maximum frame rate (FPS)</a></div>
      <div class="card-b flush"><table class="table">
        <thead><tr><th>Feed</th><th class="r">Decoded (fps)</th><th class="r">Output (fps)</th><th class="r">Skipped by limiter</th></tr></thead>
        <tbody id="fps-stats"></tbody></table></div></div>
    <div class="card hidden" id="hdz-check"><div class="card-h"><h3>HDZero</h3>
      <div class="spacer"></div><a href="#/settings/receivers" class="btn btn-sm">USB check</a></div>
      <div class="card-b stack" id="hdz-stats"></div></div>
    <div class="card">
      <div class="card-h">
        <label class="row tight"><input id="log-debug" class="switch" type="checkbox" disabled>Verbose logging</label>
        <select id="log-filter" class="select" aria-label="Filter logs">
          <option value="">All messages</option><option value="issues">Warnings and errors</option>
          <option value="hdz">HDZero</option><option value="elrs">ELRS</option>
        </select>
        <label class="row tight"><input id="log-raw" type="checkbox">Original text</label>
        <div class="spacer"></div>
        <button class="btn btn-sm" id="log-pause">Pause</button>
        <button class="btn btn-sm" id="log-export">Export log</button>
      </div>
      <div class="log" id="log" role="log" aria-live="off"></div>
    </div>`);
  const box = $('#log', el), debug = $('#log-debug', el), raw = $('#log-raw', el);
  const filter = $('#log-filter', el), pause = $('#log-pause', el);
  let lines = [], seq = 0, alive = true, paused = false, busy = false;
  function stats() {
    const feeds = slots().filter(p => !p.timing_only);
    $('#fps-check', el).classList.toggle('hidden', !feeds.length);
    const rates = feeds.map(p => `<tr><td>${p.slot} · ${esc(p.name)}</td><td class="r">${p.fps ?? 0}</td>
      <td class="r">${p.output_fps ?? 0}</td><td class="r">${p.fps_skipped ?? 0}</td></tr>`).join('');
    const fps = $('#fps-stats', el);
    if (fps.dataset.rates !== rates) { fps.dataset.rates = rates; fps.innerHTML = rates; }
    const rows = feeds.filter(p => p.hdz && !p.video);
    $('#hdz-check', el).classList.toggle('hidden', !rows.length);
    $('#hdz-stats', el).innerHTML = rows.map(p => {
      const h = p.hdz;
      const details = h.msps ? t('Last frame {0} · {1} frames · {2} dropped · {3} input gaps · USB / front end / equalizer drops {4} / {5} / {6}',
        [h.age_ms < 0 ? '—' : h.age_ms + ' ms', h.frames, h.frame_dropped, h.input_gaps, h.usb_dropped, h.fe_dropped, h.eq_dropped]) : '';
      return `<div><b>${p.slot} · ${esc(p.name)} · ${esc(p.channel)}</b>　${esc(hdzInfo(p))}
        <div class="mono muted">${esc(details)}</div>${h.fault ? `<div class="warn-t">${esc(h.fault)}</div>` : ''}</div>`;
    }).join('');
  }
  const off = onState(stats);
  stats();
  const visible = l => ({issues: /^[WE]/, hdz: /hdzero|hdz /i, elrs: /ELRS|CRSF/}[filter.value] || /./).test(l);
  const formatted = l => formatLog(l, raw.checked);
  function render(batch = null) {
    const atEnd = !batch || box.scrollTop + box.clientHeight >= box.scrollHeight - 24;
    if (!batch) box.replaceChildren();
    const frag = document.createDocumentFragment();
    for (const line of (batch || lines).filter(visible)) {
      const item = document.createElement('div');
      item.className = line[0];
      item.textContent = formatted(line);
      frag.append(item);
    }
    box.append(frag);
    while (box.childElementCount > 1000) box.firstElementChild.remove();
    if (atEnd) box.scrollTop = box.scrollHeight;
  }
  raw.onchange = filter.onchange = () => render();
  pause.onclick = () => {
    paused = !paused;
    pause.textContent = paused ? t('Resume') : t('Pause');
  };
  debug.onchange = async () => {
    busy = debug.disabled = true;
    try {
      const response = await fetch('/api/debug', {method:'POST', headers:{'X-PlayRX':'1'}, body:JSON.stringify({enabled:debug.checked})});
      const result = await response.json();
      if (!response.ok) throw new Error(result.error);
      debug.checked = result.debug;
    } catch (e) { debug.checked = !debug.checked; toast(e.message); }
    finally { busy = debug.disabled = false; }
  };
  $('#log-export', el).onclick = () => {
    const text = lines.filter(visible).map(formatted).join('\r\n');
    const link = document.createElement('a');
    link.href = URL.createObjectURL(new Blob(['\uFEFF', text], {type:'text/plain;charset=utf-8'}));
    link.download = 'PlayRX-' + new Date().toISOString().replaceAll(':', '-') + '.txt';
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 10000);
  };
  const stop = every(500, async () => {
    if (paused) return;
    const j = await get('/api/log?since=' + seq);
    if (!alive || paused) return;
    if (!busy) { debug.disabled = false; debug.checked = j.debug; }
    if (j.seq < seq) { lines = []; box.replaceChildren(); }
    seq = j.seq;
    if (!j.lines.length) return;
    lines = lines.concat(j.lines).slice(-1000);
    render(j.lines);
  }, () => alive);
  return () => { alive = false; stop(); off(); };
}
