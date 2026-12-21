// Native captions share the editable web/locales/*.json catalog with the web UI.
#pragma once
#include <cctype>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <utility>

namespace arx::i18n {
namespace detail {
// Accept the JSON string escapes used by editable language files, including
// escaped UTF-16 pairs. Only the top-level messages object is retained.
class Json {
public:
  explicit Json(const std::string &text) : _text(text) {}
  bool messages(std::map<std::string, std::string> &out) {
    if (_text.compare(0, 3, "\xEF\xBB\xBF") == 0) _at = 3;  // Windows editors may add a UTF-8 BOM
    if (!take('{')) return false;
    if (!take('}')) {
      do {
        std::string key;
        if (!string(key) || !take(':')) return false;
        if (key == "messages") {
          if (!take('{')) return false;
          if (!take('}')) {
            do {
              std::string k, v;
              if (!string(k) || !take(':') || !string(v)) return false;
              out[k] = std::move(v);
            } while (take(','));
            if (!take('}')) return false;
          }
        } else if (!skip(0)) return false;
      } while (take(','));
      if (!take('}')) return false;
    }
    space();
    return _at == _text.size();
  }

private:
  void space() {
    while (_at < _text.size() && std::isspace(static_cast<unsigned char>(_text[_at]))) ++_at;
  }
  bool take(char c) {
    space();
    if (_at == _text.size() || _text[_at] != c) return false;
    ++_at;
    return true;
  }
  bool hex(unsigned &n) {
    n = 0;
    for (int i = 0; i < 4; ++i) {
      if (_at == _text.size()) return false;
      const char c = _text[_at++];
      const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (v < 0) return false;
      n = (n << 4) | static_cast<unsigned>(v);
    }
    return true;
  }
  static void utf8(std::string &out, unsigned c) {
    if (c < 0x80) out += static_cast<char>(c);
    else if (c < 0x800) out += static_cast<char>(0xC0 | (c >> 6)), out += static_cast<char>(0x80 | (c & 63));
    else if (c < 0x10000) {
      out += static_cast<char>(0xE0 | (c >> 12));
      out += static_cast<char>(0x80 | ((c >> 6) & 63));
      out += static_cast<char>(0x80 | (c & 63));
    } else {
      out += static_cast<char>(0xF0 | (c >> 18));
      out += static_cast<char>(0x80 | ((c >> 12) & 63));
      out += static_cast<char>(0x80 | ((c >> 6) & 63));
      out += static_cast<char>(0x80 | (c & 63));
    }
  }
  bool string(std::string &out) {
    if (!take('"')) return false;
    while (_at < _text.size()) {
      const char c = _text[_at++];
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) return false;
      if (c != '\\') { out += c; continue; }
      if (_at == _text.size()) return false;
      switch (_text[_at++]) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          unsigned cp, low;
          if (!hex(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (_at + 2 > _text.size() || _text.compare(_at, 2, "\\u") != 0) return false;
            _at += 2;
            if (!hex(low) || low < 0xDC00 || low > 0xDFFF) return false;
            cp = 0x10000 + ((cp - 0xD800) << 10) + low - 0xDC00;
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) return false;
          utf8(out, cp);
          break;
        }
        default: return false;
      }
    }
    return false;
  }
  bool skip(int depth) {
    if (depth > 32) return false;
    space();
    if (_at == _text.size()) return false;
    if (_text[_at] == '"') { std::string ignored; return string(ignored); }
    const char open = _text[_at];
    if (open == '{' || open == '[') {
      ++_at;
      const char close = open == '{' ? '}' : ']';
      if (take(close)) return true;
      do {
        if (open == '{') { std::string key; if (!string(key) || !take(':')) return false; }
        if (!skip(depth + 1)) return false;
      } while (take(','));
      return take(close);
    }
    const size_t begin = _at;
    while (_at < _text.size() && _text[_at] != ',' && _text[_at] != '}' && _text[_at] != ']' &&
           !std::isspace(static_cast<unsigned char>(_text[_at]))) ++_at;
    return _at != begin;
  }
  const std::string &_text;
  size_t _at = 0;
};

inline std::mutex mutex;
inline std::map<std::string, std::string> catalog;

inline std::map<std::string, std::string> chinese_defaults() {
  return {
    {" (simulated adapters)", "（模拟适配器）"},
    {"Low latency", "低延迟"},
    {"no video", "无画面"},
    {"  —  low latency  ·  F11 / double-click: full screen", "  —  低延迟  ·  F11 / 双击：全屏"},
    {"The {product} window could not start ({error}).\n\nIt needs the Microsoft Edge WebView2 Runtime, which Windows 11 includes. The UI is also at {url} in any browser.",
     "无法启动 {product} 窗口（{error}）。\n\n需要 Microsoft Edge WebView2 Runtime，Windows 11 已自带。也可以在任意浏览器中访问 {url} 打开界面。"},
    {"The window could not start ({error}). The UI is also at {url} in any browser.",
     "无法启动窗口（{error}）。也可以在任意浏览器中访问 {url} 打开界面。"},
  };
}
}  // namespace detail

// Each reload swaps the complete catalog under one lock. A bad file keeps usable
// built-in native captions, and window threads never see a partial update.
inline bool load(const std::filesystem::path &web_dir, const std::string &language) {
  auto next = language == "zh-CN" ? detail::chinese_defaults() : std::map<std::string, std::string>{};
  std::ifstream file(web_dir / "locales" / (language + ".json"), std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  std::map<std::string, std::string> values;
  const bool ok = file.is_open() && detail::Json(text).messages(values);
  if (ok) for (auto &[key, value] : values) next[key] = std::move(value);
  std::lock_guard<std::mutex> lock(detail::mutex);
  detail::catalog = std::move(next);
  return ok;
}

inline std::string tr(const std::string &source) {
  std::lock_guard<std::mutex> lock(detail::mutex);
  const auto found = detail::catalog.find(source);
  return found == detail::catalog.end() ? source : found->second;
}
inline std::string tr(const std::string &source, std::initializer_list<std::pair<std::string, std::string>> values) {
  std::string text = tr(source);
  for (const auto &[name, value] : values) {
    const std::string token = "{" + name + "}";
    size_t at = 0;
    while ((at = text.find(token, at)) != std::string::npos) {
      text.replace(at, token.size(), value);
      at += value.size();
    }
  }
  return text;
}
}  // namespace arx::i18n
