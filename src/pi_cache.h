#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include "json_text.h"

//Caches the last good reply from each Pi endpoint. No locking: the sketch guards it with a mutex.

enum class PiEndpoint { Stats = 0, Report = 1, Thresholds = 2 };

//Percent-encodes everything but RFC 3986 unreserved characters
inline std::string urlEncode(const std::string &text) {
  std::string encoded;
  for (char c : text) {
    bool plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                 c == '-' || c == '_' || c == '.' || c == '~';
    if (plain) {
      encoded += c;
    } else {
      char escape[4];
      snprintf(escape, sizeof(escape), "%%%02X", (unsigned char)c);
      encoded += escape;
    }
  }
  return encoded;
}

inline std::string piPath(PiEndpoint e, const std::string &device) {
  if (e == PiEndpoint::Thresholds) return "/thresholds";
  if (e == PiEndpoint::Stats) return "/stats?window=24h&device=" + urlEncode(device);
  return "/reports/latest?device=" + urlEncode(device);
}

class PiCache {
public:
  static const unsigned long ROUND_MS = 300000;

  //True on the first call, while the round has endpoints left, and again ROUND_MS after the round started
  bool due(unsigned long now) {
    if (!started_ || (nextIndex_ >= COUNT && now - roundStart_ >= ROUND_MS)) {
      started_ = true;
      roundStart_ = now;
      nextIndex_ = 0;
    }
    return nextIndex_ < COUNT;
  }

  //Only call after due() returned true
  PiEndpoint next() {
    PiEndpoint e = (PiEndpoint)nextIndex_;
    if (nextIndex_ < COUNT) nextIndex_++;
    return e;
  }

  //Largest body kept per endpoint, so the sketch can refuse bigger replies before reading them
  static size_t bodyCap(PiEndpoint e) { return capFor(e); }

  //A 200 reply whose body was over bodyCap and was not read. Keeps the previous body, like record().
  void recordTooLarge(PiEndpoint e, unsigned long now) {
    (void)now;
    Entry &entry = entries_[(int)e];
    entry.none = false;
    entry.error = "reply too large";
  }

  //Pass the body with std::move(): it can be 6 KB, and it is kept without copying
  void record(PiEndpoint e, int httpCode, std::string body, unsigned long now) {
    Entry &entry = entries_[(int)e];
    if (httpCode == 200) {
      trim(body);
      entry.none = false;
      if (body.size() > capFor(e)) {
        entry.error = "reply too large";
      } else if (!balancedObject(body)) {
        entry.error = "not JSON";
      } else {
        entry.body = std::move(body);
        entry.hasBody = true;
        entry.fetchedAt = now;
        entry.error.clear();
      }
    } else if (httpCode == 404 && e == PiEndpoint::Report) {
      entry.body.clear();
      entry.hasBody = false;
      entry.none = true;
      entry.error.clear();
    } else if (httpCode <= 0) {
      entry.none = false;
      entry.error = "unreachable";
    } else {
      entry.none = false;
      entry.error = "HTTP " + std::to_string(httpCode);
    }
  }

  void markUnconfigured() {
    for (Entry &entry : entries_) entry.error = "Pi not configured";
  }

  std::string json(unsigned long now) const {
    //One allocation: the bodies can total 12 KB, and growth or a chain of + would hold several copies
    size_t length = 64;
    for (const Entry &entry : entries_) length += entry.body.size() + entry.error.size() + 80;
    std::string text;
    text.reserve(length);
    text = "{\"stats\":";
    appendEntry(text, entries_[0], now);
    text += ",\"report\":";
    appendEntry(text, entries_[1], now);
    text += ",\"thresholds\":";
    appendEntry(text, entries_[2], now);
    text += "}";
    return text;
  }

  bool thresholdsBody(std::string &out) const {
    const Entry &entry = entries_[2];
    if (!entry.hasBody) return false;
    out = entry.body;
    return true;
  }

private:
  struct Entry {
    std::string body;
    bool hasBody = false;
    bool none = false;
    unsigned long fetchedAt = 0;
    std::string error;
  };
  static const int COUNT = 3;

  Entry entries_[COUNT];
  bool started_ = false;
  int nextIndex_ = 0;
  unsigned long roundStart_ = 0;

  static size_t capFor(PiEndpoint e) {
    switch (e) {
      case PiEndpoint::Stats: return 6144;
      case PiEndpoint::Report: return 4096;
      default: return 2048;
    }
  }

  static void trim(std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && isSpace(s[a])) a++;
    while (b > a && isSpace(s[b - 1])) b--;
    s.erase(b);
    s.erase(0, a);
  }

  //One top-level object with balanced {} and [], strings closed. Not a full grammar check.
  static bool balancedObject(const std::string &s) {
    if (s.empty() || s[0] != '{') return false;
    std::string stack;
    bool inString = false;
    for (size_t i = 0; i < s.size(); i++) {
      char c = s[i];
      if (inString) {
        if (c == '\\') i++;
        else if (c == '"') inString = false;
        continue;
      }
      if (c == '"') {
        inString = true;
      } else if (c == '{' || c == '[') {
        stack += c;
        if (c == '{') {  //an object must continue with a key or close
          size_t j = i + 1;
          while (j < s.size() && isSpace(s[j])) j++;
          if (j >= s.size() || (s[j] != '"' && s[j] != '}')) return false;
        }
      } else if (c == '}' || c == ']') {
        if (stack.empty() || stack.back() != (c == '}' ? '{' : '[')) return false;
        stack.pop_back();
        if (stack.empty() && i != s.size() - 1) return false;
      }
    }
    return stack.empty() && !inString;
  }

  static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

  //Unsigned subtraction handles the millis wrap; a negative 32-bit difference means now is behind
  static unsigned long ageSeconds(const Entry &entry, unsigned long now) {
    int32_t diff = (int32_t)(uint32_t)(now - entry.fetchedAt);
    return diff < 0 ? 0 : (unsigned long)diff / 1000;
  }

  static void appendEntry(std::string &text, const Entry &entry, unsigned long now) {
    text += "{\"age_s\":";
    text += entry.hasBody ? std::to_string(ageSeconds(entry, now)) : "null";
    text += ",\"error\":";
    text += entry.error.empty() ? "null" : jsonString(entry.error);
    text += ",\"none\":";
    text += jsonBool(entry.none);
    text += ",\"body\":";
    if (entry.hasBody) {
      text += entry.body;
    } else {
      text += "null";
    }
    text += "}";
  }
};
