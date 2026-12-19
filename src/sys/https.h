// Minimal HTTP(S)/1.1 client with keep-alive, one connection per instance (spec 3.4, 6.7).
#pragma once

#include <Arduino.h>
#include <NetworkClient.h>
#include <NetworkClientSecure.h>

// Body handed to a ResponseSink: de-chunks and stops at Content-Length, so parsers can
// read it as a plain Stream.
class BodyStream : public Stream {
 public:
  void reset(Client* c, bool chunked, int contentLength);
  int available() override;
  int read() override;
  int peek() override;
  size_t readBytes(char* buffer, size_t length) override;
  size_t write(uint8_t) override { return 0; }
  bool done() const { return done_; }
  // Reads and discards the rest of the body (keeps the connection usable).
  void drain();

 private:
  bool nextChunk();
  Client* c_ = nullptr;
  bool chunked_ = false;
  bool done_ = true;
  long remaining_ = 0;  // bytes left in the body (or current chunk); -1 = until close
};

struct ResponseSink {
  virtual ~ResponseSink() = default;
  virtual void onHeader(const char* name, const char* value) {}
  // Called for 2xx and error responses that have a body. Read as much as needed.
  virtual void onBody(int status, Stream& body) {}
};

class Https {
 public:
  // tls = false: plain HTTP on port 80 (used for public cover images only).
  explicit Https(bool tls = true) : tls_(tls) { c_ = tls ? static_cast<Client*>(&secure_) : &plain_; }
  // Connect (or keep) a TLS connection to host. Closes any connection to another host first.
  bool begin(const char* host);
  // Returns the HTTP status, or 0 on a transport error. retryAfterS is -1 when absent.
  int request(const char* method, const char* path, const char* bearer, const char* contentType,
              const char* body, ResponseSink* sink, int* retryAfterS = nullptr);
  void close();
  // True when the last request() went over a connection that had served an earlier request.
  bool reused() const { return reused_; }
  const char* host() const { return host_; }

 private:
  bool readLine(char* buf, size_t len, uint32_t timeoutMs);
  static const char* rootsFor(const char* host);
  NetworkClientSecure secure_;
  NetworkClient plain_;
  Client* c_;
  bool tls_;
  BodyStream body_;
  char host_[48] = {};
  bool reused_ = false;
  uint32_t requests_on_conn_ = 0;
};
