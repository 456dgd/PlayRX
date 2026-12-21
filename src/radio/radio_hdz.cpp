// Play League: the HDZero half of the radio. Its watch runs upstream kepyur's HDZero decoder (third_party/kepyur
// native/dsp/hdz, from kepyur-hd; GPL-2.0) the way upstream's radio does (native/radio/watch_hdz.cpp), on fewer
// threads: the DSP thread unpacks a bank, follows the signal level with the gain and resamples it (40 -> 27 MS/s,
// the carrier to 0 Hz); the front-end thread finds the symbols (sync, FFT); the equalizer thread equalizes them,
// reads the data link and decodes each whole frame (block decode + colour, ~1.5 ms) to the FrameSink.
// One antenna (path A) for now.
#include "radio.h"
#include "perf.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <sstream>

#include "blocks.h"
#include "log.h"
#include "receiver.h"
#include "stream88xx.h"
#include "tables.h"

#include <sys/resource.h>
#include <unistd.h>
#ifdef __APPLE__
#include <pthread.h>
#include <pthread/qos.h>
#endif

namespace kp {

namespace {
constexpr int kAvgCycles = 8;        // scattered-pilot cycles the front end's channel estimate averages
constexpr int kGainBanks = 488;      // the gain controller's stretch: 100 ms at 40 MS/s
constexpr double kGainStart = 12;    // dB a watch starts at (upstream)
constexpr double kTarget = 150, kLow = 85, kHigh = 260;  // rms of the samples, 12-bit ADC units (upstream rules.h)
constexpr double kUp = 6, kDown = 18;                    // dB per change at most
constexpr int kRecentFrameMs = 500;  // timing alone can lock to a VTX on an adjacent channel

// Catch up in one step on overload. Dropping just one bank every time the queue fills can prevent the
// decoder from ever seeing the ~8 ms of contiguous samples it needs to acquire the signal again.
template <class Item, class Buffer>
void trim_backlog(std::deque<Item> &q, std::vector<Buffer> &pool, Buffer Item::*member,
                  size_t limit, std::atomic<uint64_t> &dropped) {
  if (q.size() < limit) return;
  dropped += q.size() - limit / 2;
  while (q.size() > limit / 2) {
    if (pool.size() < limit) pool.push_back(std::move(q.front().*member));
    q.pop_front();
  }
  q.front().gap = true;
}

void boost(const char *what) {
#ifdef __APPLE__
  pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
  (void)what;
#else
  const int rc = setpriority(PRIO_PROCESS, static_cast<int>(gettid()), -10);
  KP_LOGI("radio: %s thread nice -10: %s", what, rc == 0 ? "ok" : "refused");
#endif
}

// One bank of LA words -> int16 I, Q as wsdr_probe writes .cs16 (the LA value x 16): what the decoder was checked on.
void unpack16(const std::vector<uint8_t> &data, std::vector<int16_t> &out) {
  const size_t ns = data.size() / 8;
  out.resize(2 * ns);
  const uint8_t *p = data.data();
  for (size_t i = 0; i < ns; i++) {
    uint64_t w;
    std::memcpy(&w, p + 8 * i, 8);
    out[2 * i] = static_cast<int16_t>(wsdr::la_i(w) * 16);
    out[2 * i + 1] = static_cast<int16_t>(wsdr::la_q(w) * 16);
  }
}
}  // namespace

void Radio::start_hdz() {
  if (_hdz_started) return;
  _hdz_started = true;
  _hquit = false;
  _hfront = std::thread([this] { hdz_frontend_loop(); });
  _heqz = std::thread([this] { hdz_equalize_loop(); });
  KP_LOGI("radio: HDZero threads started");
}

void Radio::stop_hdz() {
  if (!_hdz_started) return;
  _hquit = true;
  _hfqcv.notify_all();
  _heqcv.notify_all();
  if (_hfront.joinable()) _hfront.join();
  if (_heqz.joinable()) _heqz.join();
  _hdz_started = false;
  {
    std::lock_guard<std::mutex> l(_hfqm);
    _hfq.clear();
  }
  {
    std::lock_guard<std::mutex> l(_heqm);
    _heq.clear();
  }
  _hrs.reset();
}

void Radio::reset_hdz() {
  _hrs.reset();
  _hinput_gaps = _hfdropped = _hedropped = 0;
  {
    std::lock_guard<std::mutex> l(_hfqm);
    for (auto &f : _hfq)
      if (_hfpool.size() < 2 * kHdzFeQueue) _hfpool.push_back(std::move(f.y));
    _hfq.clear();
  }
  {
    std::lock_guard<std::mutex> l(_heqm);
    for (auto &e : _heq)
      if (_hepool.size() < kHdzEqQueue) _hepool.push_back(std::move(e.syms));
    _heq.clear();
  }
  std::lock_guard<std::mutex> l(_m);
  _hstat = {};
  _hframes = _hacquired = _hlost = 0;
  _hlast_frame_ms = -1;
  _hfps = 0;
  _hosd = {};
}

void Radio::begin_watch_hdz() {
  start_hdz();
  _hg_pow = 0;
  _hg_banks = 0;
  _hg_skip = false;
  _hgain_max = _rx ? _rx->caps().gain_max : 45;
  if (_hgain_max <= 0) _hgain_max = 45;
  std::lock_guard<std::mutex> l(_m);
  _hgain_ref = _gain_db >= 0 ? _gain_db : 30;  // the gate's scale (AGC: as the default 30 dB)
  _hgain = std::min(kGainStart, _hgain_max);
  _hgain_status = _hgain;
  _hlevel_rms = 0;
  _lv_comp_db = _lv_comp_next = static_cast<float>(_hgain_ref - _hgain);
  _lv_comp_delay = 0;
}

// Every 100 ms of samples: the level, and the gain moved towards the clean range when it is outside it.
void Radio::hdz_gain(const Bank &b) {
  (void)b;
  for (size_t i = 0; i + 1 < _hiq.size(); i += 32) {  // every 16th sample
    const double a = _hiq[i] / 16.0, q = _hiq[i + 1] / 16.0;
    _hg_pow += a * a + q * q;
  }
  if (++_hg_banks < kGainBanks) return;
  const double n = static_cast<double>(kGainBanks) * (_hiq.size() / 32);
  const double rms = std::sqrt(_hg_pow / std::max(n, 1.0));
  _hg_pow = 0;
  _hg_banks = 0;
  {
    std::lock_guard<std::mutex> l(_m);
    _hlevel_rms = rms;
  }
  if (_hg_skip) {  // this stretch holds samples of both gains
    _hg_skip = false;
    return;
  }
  if (rms >= kLow && rms <= kHigh) return;
  const double want = 20 * std::log10(kTarget / std::max(rms, 1e-3));
  const double g = std::clamp(_hgain + std::round(std::clamp(want, -kDown, kUp)), 0.0, _hgain_max);
  if (g == _hgain) return;
  KP_LOGD("hdzero gain: level %.0f, %.0f -> %.0f dB", rms, _hgain, g);
  _hgain = g;
  _hg_skip = true;
  _lv_comp_next = static_cast<float>(_hgain_ref - g);
  _lv_comp_delay = 8;  // the stream applies it ~6 banks on
  wsdr::RxSettings s = _rx->settings();
  s.agc = false;
  s.gain_db = g;  // the gain alone: the running stream follows it (wifi-sdr-0003 live gain), no restart
  _rx->set(s);
  std::lock_guard<std::mutex> l(_m);
  _hgain_status = g;
}

void Radio::handle_watch_hdz(Bank &b) {
  lowlat_thread();
  double req;
  {
    std::lock_guard<std::mutex> l(_m);
    req = _req_hz;
  }
  if (std::fabs(b.centre_hz + b.shift_hz - req) > 1e3 || b.fs != 40e6) return;  // from before the retune
  const bool gap = _hrs && (b.seq != _hnext_seq || b.gen != _fe_gen || b.shift_hz != _hrs_shift);
  if (gap) ++_hinput_gaps;
  if (!_hrs || b.shift_hz != _hrs_shift) {
    // the carrier sits at shift_hz (requested - hardware centre) in the samples
    _hrs = std::make_unique<hdz::Resampler>(b.shift_hz);
    _hrs_shift = b.shift_hz;
    KP_LOGI("radio: HDZero, carrier at %+.3f MHz of the centre %.1f MHz", b.shift_hz / 1e6, b.centre_hz / 1e6);
  } else if (b.gen != _fe_gen) {
    std::string why;
    if (_rx) why = _rx->status().last_fault;
    KP_LOGW("radio: HDZero stream restarted (gen %u, %s), resynchronizing", b.gen, why.c_str());
  }
  _fe_gen = b.gen;
  _hnext_seq = b.seq + 1;
  unpack16(b.data, _hiq);
  measure(b);
  hdz_gain(b);
  std::vector<std::complex<float>> y;
  {
    std::lock_guard<std::mutex> l(_hfqm);
    if (!_hfpool.empty()) {
      y = std::move(_hfpool.back());
      _hfpool.pop_back();
    }
  }
  const size_t pairs = _hiq.size() / 2;
  y.resize(pairs * hdz::Resampler::UP / hdz::Resampler::DOWN + 2);
  y.resize(_hrs->process(_hiq.data(), pairs, y.data()));
  {
    std::lock_guard<std::mutex> l(_hfqm);
    trim_backlog(_hfq, _hfpool, &HBlock::y, _lowlat ? kHdzFeQueue / 2 : kHdzFeQueue, _hfdropped);
    _hfq.push_back(HBlock{std::move(y), _epoch_seen, _hrs_shift, b.t_s, gap});
  }
  _hfqcv.notify_one();
}

void Radio::hdz_frontend_loop() {
  boost("hdz front end");
  arx::perf::name_thread(_tag + " hdz front end");
  std::shared_ptr<hdz::FrontEnd> fe;  // shared with the batches the equalizer thread still holds
  uint64_t watch = 0;
  double busy = 0, shift = 0;
  int64_t t0 = now_ms(), report = t0;
  uint64_t last_gaps = 0;
  bool locked = false;
  while (!_hquit && !_stop) {
    HBlock blk;
    bool have = false;
    {
      std::unique_lock<std::mutex> l(_hfqm);
      _hfqcv.wait_for(l, std::chrono::milliseconds(200), [&] { return !_hfq.empty() || _hquit || _stop; });
      if (!_hfq.empty()) {
        blk = std::move(_hfq.front());
        _hfq.pop_front();
        have = true;
      }
    }
    if (!have && fe) {  // 200 ms without samples: not watching HDZero now (or the stream stalled)
      fe.reset();
    }
    if (have && blk.watch == _mode_epoch) {
      lowlat_thread();
      const auto ta = std::chrono::steady_clock::now();
      if (!fe || blk.watch != watch || blk.shift != shift) {
        fe = std::make_shared<hdz::FrontEnd>(blk.shift, kAvgCycles, 1);
        if (blk.watch != watch) last_gaps = 0, locked = false;
        watch = blk.watch;
        shift = blk.shift;
      }
      std::vector<hdz::EqIn> syms;
      {
        std::lock_guard<std::mutex> l(_heqm);
        if (!_hepool.empty()) {
          syms = std::move(_hepool.back());
          _hepool.pop_back();
        }
      }
      syms.clear();
      // Around 5 symbols per bank. Reserve before pushing to avoid copying partially filled EqIn objects.
      if (syms.capacity() < 8) syms.reserve(8);
      if (blk.gap) fe->sync_gap(syms);
      // Skip the FIR tail from before the break. The next lock recovers the oscillator's arbitrary phase.
      const size_t skip = blk.gap ? std::min<size_t>(hdz::Resampler::TAPS, blk.y.size()) : 0;
      fe->push_sync(blk.y.data() + skip, blk.y.size() - skip, syms);
      busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - ta).count();
      const bool ready = !syms.empty() && watch == _mode_epoch;
      {
        std::lock_guard<std::mutex> l(_heqm);
        if (!ready) {
          if (_hepool.size() < kHdzEqQueue) _hepool.push_back(std::move(syms));
        } else {
          trim_backlog(_heq, _hepool, &HBatch::syms, _lowlat ? kHdzEqQueue / 2 : kHdzEqQueue, _hedropped);
          _heq.push_back(HBatch{fe, std::move(syms), false, blk.t_s, watch});
        }
      }
      if (ready) _heqcv.notify_one();
      std::lock_guard<std::mutex> l(_hfqm);
      if (_hfpool.size() < 2 * kHdzFeQueue) _hfpool.push_back(std::move(blk.y));
    }
    const int64_t t = now_ms();
    if (t - report >= 100) {
      report = t;
      bool changed = false;
      {
        std::lock_guard<std::mutex> l(_m);
        if (watch == _mode_epoch) {
          _hstat = fe ? fe->status() : hdz::Status{};
          const bool picture = _hstat.locked && _hlast_frame_ms >= 0 && t - _hlast_frame_ms < kRecentFrameMs;
          if (picture != locked) {
            changed = true;
            locked = picture;
            if (locked) ++_hacquired;
            else ++_hlost;
          }
        }
      }
      if (changed) KP_LOGI("radio: HDZero signal: %s", locked ? "locked" : "searching");
    }
    if (t - t0 >= 1000) {
      const uint64_t in = _hinput_gaps, front = _hfdropped, eq = _hedropped;
      if (in + front + eq > last_gaps)
        KP_LOGW("radio: HDZero gaps: input %llu front end %llu equalize %llu",
                (unsigned long long)in, (unsigned long long)front, (unsigned long long)eq);
      last_gaps = in + front + eq;
      std::lock_guard<std::mutex> l(_m);
      _hfload = busy / ((t - t0) / 1000.0);
      busy = 0;
      t0 = t;
    }
  }
}

void Radio::hdz_equalize_loop() {
  boost("hdz equalize");
  arx::perf::name_thread(_tag + " hdz decode");
  std::vector<uint8_t> rgbx(static_cast<size_t>(hdz::W) * hdz::H * 4);
  std::vector<std::vector<hdz::EqIn>> done;  // batches the equalizer gave back
  uint64_t watch = 0, frames_at = 0;
  double busy = 0;
  int64_t t0 = now_ms();
  uint64_t link_packets = 0;
  std::weak_ptr<hdz::FrontEnd> link_fe;
  double t_in = 0;  // when the samples of the batch in hand arrived
  // a frame's picture stream -> pixels -> the FrameSink (on this thread: ~1.5 ms a frame). Low latency: in strips of
  // 10 picture rows (80 lines) as they are equalized, each line at once to the LineSink (as two fields of 360 lines,
  // the way analog's come), the whole frame to the FrameSink with its last strip.
  const hdz::FrontEnd::FrameFn on_cells = [&](const uint8_t *cells, size_t n, int row0, int row1) {
    if (watch != _mode_epoch || _stop) return;
    hdz::decode_rows(cells, n, rgbx.data(), row0, row1);
    if (_lines && _lowlat.load(std::memory_order_relaxed)) {
      std::lock_guard<std::mutex> delivery(_delivery);
      if (watch != _mode_epoch || _stop) return;
      for (int y = 8 * row0; y < 8 * row1; y++) {
        Line ln{rgbx.data() + static_cast<size_t>(y) * hdz::W * 4, hdz::W, y / 2, (y & 1) ? 0 : 1, hdz::H / 2, nullptr};
        ln.t_s = t_in;
        _lines(ln);
      }
    }
    if (row1 != hdz::ROWS) return;
    {
      std::lock_guard<std::mutex> delivery(_delivery);
      if (watch != _mode_epoch || _stop) return;
      if (_frames) _frames(Frame{rgbx.data(), hdz::W, hdz::H, nullptr});
    }
    std::lock_guard<std::mutex> l(_m);
    if (watch == _mode_epoch) {
      ++_hframes;
      _hlast_frame_ms = now_ms();
    }
  };
  while (!_hquit && !_stop) {
    HBatch b;
    {
      std::unique_lock<std::mutex> l(_heqm);
      _heqcv.wait_for(l, std::chrono::milliseconds(200), [&] { return !_heq.empty() || _hquit || _stop; });
      if (!_heq.empty()) {
        b = std::move(_heq.front());
        _heq.pop_front();
      }
    }
    if (b.fe && b.watch == _mode_epoch) {
      lowlat_thread();
      if (b.watch != watch) {
        watch = b.watch;
        frames_at = 0;
        t0 = now_ms();
        busy = 0;
      }
      const auto ta = std::chrono::steady_clock::now();
      if (b.gap) b.fe->equalize_gap();  // symbols are missing: the frame in progress is dropped
      done.clear();
      b.fe->set_strips(_lowlat.load(std::memory_order_relaxed) ? 10 : 0);
      t_in = b.t_s;
      b.fe->equalize(std::move(b.syms), on_cells, done);  // (it keeps the batch a few rounds)
      if (const hdz::Osd &o = b.fe->osd(); o.packets != link_packets || link_fe.expired()) {
        std::lock_guard<std::mutex> l(_m);
        if (watch == _mode_epoch) _hosd = o, link_packets = o.packets, link_fe = b.fe;
      }
      busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - ta).count();
      b.fe.reset();
      std::lock_guard<std::mutex> l(_heqm);
      for (auto &v : done)
        if (_hepool.size() < kHdzEqQueue) _hepool.push_back(std::move(v));
    }
    const int64_t t = now_ms();
    if (t - t0 >= 1000) {
      std::lock_guard<std::mutex> l(_m);
      if (watch == _mode_epoch) {
        _hfps = static_cast<float>((_hframes - frames_at) * 1000.0 / (t - t0));
        frames_at = _hframes;
      }
      _heload = busy / ((t - t0) / 1000.0);
      busy = 0;
      t0 = t;
    }
  }
}

// The status's watch part while watching HDZero (under _m): the keys the analog watch has, for the UI, and HDZero's own.
void Radio::status_hdz(std::ostream &o) {
  // the front end's lock is its timing alone (it also comes and goes on a transmitter a channel away): locked
  // here means a picture, with a recent frame (a one-second FPS snapshot can be stale).
  const int64_t age = _hlast_frame_ms < 0 ? -1 : now_ms() - _hlast_frame_ms;
  const bool locked = _hstat.locked && age >= 0 && age < kRecentFrameMs;
  const auto finite = [](double value) { return std::isfinite(value) ? value : 0.; };
  o << ",\"video\":{\"locked\":" << (locked ? "true" : "false") << ",\"lock\":" << (locked ? 1 : 0)
    << ",\"std\":\"HDZero\",\"fps\":" << (locked ? _hfps : 0) << ",\"acquisitions\":" << _hacquired
    << ",\"losses\":" << _hlost << ",\"rephases\":0"
    << ",\"clicks_repaired\":0,\"lines_kept\":0,\"colour\":true,\"hdz\":true"
    << ",\"sync\":" << (_hstat.locked ? "true" : "false") << ",\"carrier_hz\":" << finite(_hstat.carrier_hz)
    << ",\"clock_ppm\":" << finite(_hstat.clock_ppm) << ",\"evm_db\":" << finite(_hstat.evm_db) << ",\"frames\":" << _hframes
    << ",\"frame_dropped\":" << _hstat.dropped << ",\"frame_age_ms\":" << age << "}";
  o << ",\"antennas\":{\"combine\":false,\"snr_a\":" << finite(_hstat.ant_snr_db[0])
    << ",\"snr_b\":0,\"snr_c\":0,\"b_share\":0,\"a_fade\":0,\"rescued\":0,"
       "\"coherence\":0}";
  o << ",\"hdz\":{\"fe_load\":" << _hfload << ",\"eq_load\":" << _heload << ",\"fe_dropped\":" << _hfdropped.load()
    << ",\"eq_dropped\":" << _hedropped.load() << ",\"input_gaps\":" << _hinput_gaps.load()
    << ",\"gain_db\":" << _hgain_status << ",\"level\":" << _hlevel_rms;
  std::string fc;  // the flight controller's name as the VTX sends it ("BTFL"): bytes off the air
  for (int i = 1; i < 5 && _hosd.have_status && locked; i++) {
    const uint8_t c = _hosd.status[i];
    if (c > 0x20 && c < 0x7f && c != '"' && c != '\\') fc += static_cast<char>(c);
  }
  o << ",\"link_packets\":" << _hosd.packets << ",\"fc\":\"" << fc << "\",\"vtx_temp\":" << int(_hosd.status[6]) << "}";
}

}  // namespace kp
