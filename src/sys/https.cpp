#include "https.h"

#include <cstring>

#include <esp_heap_caps.h>

#include "root_cas.h"

namespace {
constexpr uint32_t kTimeoutMs = 10000;

bool ieq(const char* a, const char* b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    ++a;
    ++b;
  }
  return *a == *b;
}
}  // namespace

// ---------------- BodyStream ----------------

void BodyStream::reset(Client* c, bool chunked, int contentLength) {
  c_ = c;
  chunked_ = chunked;
  done_ = false;
  if (chunked_) {
    remaining_ = 0;
    if (!nextChunk()) done_ = true;
  } else {
    remaining_ = contentLength;  // -1: read until the server closes
    if (remaining_ == 0) done_ = true;
  }
}

bool BodyStream::nextChunk() {
  // Each chunk: "<hex size>\r\n<data>\r\n"; a 0-size chunk ends the body.
  char line[24];
  size_t n = 0;
  uint32_t start = millis();
  while (millis() - start < kTimeoutMs) {
    int ch = c_->read();
    if (ch < 0) {
      if (!c_->connected()) return false;
      delay(1);
      continue;
    }
    if (ch == '\n') {
      line[n] = 0;
      if (n == 0) continue;  // CRLF after the previous chunk's data
      long size = strtol(line, nullptr, 16);
      if (size <= 0) {
        // Trailer section ends with an empty line.
        char tmp[8];
        size_t t = 0;
        uint32_t s2 = millis();
        while (millis() - s2 < 1000) {
          int c2 = c_->read();
          if (c2 < 0) {
            delay(1);
            continue;
          }
          if (c2 == '\n') break;
          if (t < sizeof(tmp) - 1) tmp[t++] = char(c2);
        }
        return false;
      }
      remaining_ = size;
      return true;
    }
    if (ch != '\r' && n < sizeof(line) - 1) line[n++] = char(ch);
  }
  return false;
}

int BodyStream::available() {
  if (done_) return 0;
  int a = c_->available();
  if (remaining_ >= 0 && a > remaining_) a = int(remaining_);
  return a > 0 ? a : 1;  // claim 1 so stream readers keep waiting for data
}

int BodyStream::read() {
  char c;
  return readBytes(&c, 1) == 1 ? (uint8_t)c : -1;
}

int BodyStream::peek() {
  if (done_) return -1;
  uint32_t start = millis();
  while (!c_->available()) {
    if (!c_->connected() || millis() - start > kTimeoutMs) return -1;
    delay(1);
  }
  return c_->peek();
}

size_t BodyStream::readBytes(char* buffer, size_t length) {
  size_t got = 0;
  uint32_t last = millis();
  while (got < length && !done_) {
    if (remaining_ == 0) {
      if (!chunked_ || !nextChunk()) {
        done_ = true;
        break;
      }
    }
    size_t want = length - got;
    if (remaining_ > 0 && want > size_t(remaining_)) want = size_t(remaining_);
    int r = c_->read(reinterpret_cast<uint8_t*>(buffer) + got, want);
    if (r > 0) {
      got += r;
      if (remaining_ > 0) remaining_ -= r;
      if (!chunked_ && remaining_ == 0) done_ = true;
      last = millis();
    } else {
      if (!c_->connected() && !c_->available()) {
        done_ = true;
        break;
      }
      if (millis() - last > kTimeoutMs) {
        done_ = true;
        break;
      }
      delay(1);
    }
  }
  return got;
}

void BodyStream::drain() {
  char tmp[256];
  while (!done_) {
    if (readBytes(tmp, sizeof(tmp)) == 0) break;
  }
}

// ---------------- Https ----------------

const char* Https::rootsFor(const char* host) {
  if (!strcmp(host, "api.spotify.com")) return kCaApi;
  if (!strcmp(host, "accounts.spotify.com")) return kCaAccounts;
  return kSpotifyRootCAs;
}

bool Https::begin(const char* host) {
  if (c_->connected() && strcmp(host_, host) == 0) return true;
  close();
  strlcpy(host_, host, sizeof(host_));
  if (!tls_) {
    plain_.setTimeout(kTimeoutMs / 1000);
    if (!plain_.connect(host, 80)) {
      Serial.printf("[http] connect %s failed\n", host);
      host_[0] = 0;
      return false;
    }
    requests_on_conn_ = 0;
    return true;
  }
  Serial.printf("[https] connecting %s, heap free=%u largest=%u\n", host, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  secure_.setTimeout(kTimeoutMs / 1000);
  const char* roots = rootsFor(host);
  secure_.setCACert(roots);
  bool ok = secure_.connect(host, 443);
  if (!ok && roots != kSpotifyRootCAs) {  // the host may have moved to another of the known roots
    secure_.stop();
    secure_.setCACert(kSpotifyRootCAs);
    ok = secure_.connect(host, 443);
  }
  if (!ok) {
    char err[128] = {};
    secure_.lastError(err, sizeof(err));
    Serial.printf("[https] connect %s failed: %s\n", host, err);
    host_[0] = 0;
    return false;
  }
  requests_on_conn_ = 0;
  return true;
}

void Https::close() {
  c_->stop();
  host_[0] = 0;
  requests_on_conn_ = 0;
}

bool Https::readLine(char* buf, size_t len, uint32_t timeoutMs) {
  size_t n = 0;
  uint32_t start = millis();
  while (millis() - start < timeoutMs) {
    int ch = c_->read();
    if (ch < 0) {
      if (!c_->connected()) return false;
      delay(1);
      continue;
    }
    if (ch == '\n') {
      buf[n] = 0;
      return true;
    }
    if (ch != '\r' && n < len - 1) buf[n++] = char(ch);
  }
  return false;
}

int Https::request(const char* method, const char* path, const char* bearer, const char* contentType,
                   const char* body, ResponseSink* sink, int* retryAfterS) {
  if (retryAfterS) *retryAfterS = -1;
  if (!host_[0] || !c_->connected()) return 0;
  reused_ = requests_on_conn_ > 0;
  ++requests_on_conn_;

  size_t bodyLen = body ? strlen(body) : 0;
  c_->printf("%s %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: cyd-spotify/1\r\nConnection: keep-alive\r\n", method,
                 path, host_);
  c_->print("Accept-Encoding: identity\r\n");
  if (bearer && *bearer) c_->printf("Authorization: Bearer %s\r\n", bearer);
  if (contentType && *contentType) c_->printf("Content-Type: %s\r\n", contentType);
  if (strcmp(method, "GET") != 0) c_->printf("Content-Length: %u\r\n", (unsigned)bodyLen);
  c_->print("\r\n");
  if (bodyLen) c_->write(reinterpret_cast<const uint8_t*>(body), bodyLen);

  char line[256];
  if (!readLine(line, sizeof(line), kTimeoutMs)) {
    close();
    return 0;
  }
  int status = 0;
  if (sscanf(line, "HTTP/%*s %d", &status) != 1) {
    close();
    return 0;
  }
  bool chunked = false, closeAfter = false;
  int contentLength = -1;
  while (true) {
    if (!readLine(line, sizeof(line), kTimeoutMs)) {
      close();
      return 0;
    }
    if (!line[0]) break;
    char* colon = strchr(line, ':');
    if (!colon) continue;
    *colon = 0;
    char* value = colon + 1;
    while (*value == ' ') ++value;
    if (ieq(line, "Content-Length")) contentLength = atoi(value);
    else if (ieq(line, "Transfer-Encoding") && strstr(value, "chunked")) chunked = true;
    else if (ieq(line, "Connection") && ieq(value, "close")) closeAfter = true;
    else if (ieq(line, "Retry-After") && retryAfterS) *retryAfterS = atoi(value);
    if (sink) sink->onHeader(line, value);
  }

  bool hasBody = status != 204 && status != 304 && strcmp(method, "HEAD") != 0;
  if (hasBody) {
    body_.reset(c_, chunked, chunked ? 0 : contentLength);
    if (sink) sink->onBody(status, body_);
    body_.drain();
    if (!chunked && contentLength < 0) closeAfter = true;
  }
  if (closeAfter) close();
  return status;
}
