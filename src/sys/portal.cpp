#include "portal.h"

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>

#include <memory>

#include "app_config.h"
#include "callback_url.h"
#include "pkce.h"
#include "storage.h"

namespace {
std::unique_ptr<WebServer> server;
AuthCodeHandler handler;
std::string verifier, state;  // RAM only: a reboot invalidates a login in progress
std::string status_msg;
bool status_is_error = false;

const char kStyle[] =
    "<style>body{font-family:system-ui,sans-serif;background:#121212;color:#eee;max-width:640px;margin:auto;"
    "padding:16px;line-height:1.6}h1{font-size:1.3em}h2{font-size:1.05em;margin-top:1.6em;color:#1ed760}"
    "code{background:#2a2a2a;padding:2px 6px;border-radius:4px}input,textarea{width:100%;box-sizing:border-box;"
    "background:#1e1e1e;color:#eee;border:1px solid #444;border-radius:6px;padding:8px;font-size:1em}"
    "button,.btn{display:inline-block;background:#1ed760;color:#000;border:0;border-radius:20px;padding:8px 18px;"
    "font-weight:bold;text-decoration:none;margin-top:8px;font-size:1em}.err{color:#ff6b6b}.ok{color:#1ed760}"
    "</style>";

std::string html_escape(const std::string& s) {
  std::string o;
  for (char c : s) {
    switch (c) {
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '&': o += "&amp;"; break;
      case '"': o += "&quot;"; break;
      default: o += c;
    }
  }
  return o;
}

std::string random_b64url(size_t bytes) {
  uint8_t buf[32];
  for (size_t i = 0; i < bytes; i += 4) {
    uint32_t r = esp_random();
    memcpy(buf + i, &r, std::min<size_t>(4, bytes - i));
  }
  return sp::base64url(buf, bytes);
}

void send_page(const std::string& message, bool isError, int refreshS = 0) {
  std::string cid = storage::getString(storage::kClientId);
  std::string h = "<!doctype html><html><head><meta charset=utf-8><meta name=viewport "
                  "content='width=device-width,initial-scale=1'><title>CYD Spotify 登入</title>";
  if (refreshS) h += "<meta http-equiv=refresh content='" + std::to_string(refreshS) + ";url=/'>";
  h += kStyle;
  h += "</head><body><h1>CYD Spotify 遙控器：登入</h1>";
  if (!message.empty()) h += std::string("<p class=") + (isError ? "err" : "ok") + ">" + html_escape(message) + "</p>";
  h += "<h2>1. 建立 Spotify App</h2><p>到 <a style='color:#1ed760' href='https://developer.spotify.com/dashboard' "
       "target=_blank>Spotify for Developers</a> 建立 App，Redirect URI 填：<br><code id=ru>";
  h += cfg::kRedirectUri;
  h += "</code> <button onclick=\"navigator.clipboard.writeText(document.getElementById('ru').innerText)\">複製"
       "</button><br>API 勾選 Web API。</p>";
  h += "<h2>2. 貼上 Client ID</h2><form method=post action=/clientid><input name=cid maxlength=32 value='";
  h += html_escape(cid);
  h += "' placeholder='32 個英數字'><button>儲存</button></form>";
  if (sp::isValidClientId(cid)) {
    h += "<h2>3. 登入</h2><a class=btn href=/login target=_blank>登入 Spotify</a>"
         "<p>看到無法連線時，把網址列整串複製下來，貼回這裡：</p>"
         "<form method=post action=/callback><textarea name=url rows=4 placeholder='http://127.0.0.1:8989/login?code=...'>"
         "</textarea><button>完成登入</button></form>";
  }
  h += "</body></html>";
  server->send(200, "text/html; charset=utf-8", h.c_str());
}

void handle_root() { send_page(status_msg, status_is_error); }

void handle_client_id() {
  std::string cid = server->arg("cid").c_str();
  cid.erase(0, cid.find_first_not_of(" \t\r\n"));
  cid.erase(cid.find_last_not_of(" \t\r\n") + 1);
  if (!sp::isValidClientId(cid)) {
    send_page("Client ID 格式不對：應該是 32 個英文字母和數字。", true);
    return;
  }
  storage::putString(storage::kClientId, cid);
  send_page("Client ID 已儲存。", false);
}

void handle_login() {
  std::string cid = storage::getString(storage::kClientId);
  if (!sp::isValidClientId(cid)) {
    send_page("請先填 Client ID。", true);
    return;
  }
  verifier = random_b64url(32);
  state = random_b64url(12);
  std::string url = sp::buildAuthorizeUrl(cid, sp::codeChallengeS256(verifier), state);
  server->sendHeader("Location", url.c_str());
  server->send(302, "text/plain", "");
}

void handle_callback() {
  if (verifier.empty()) {
    send_page("CYD 剛重新啟動過，請重新按「登入 Spotify」。", true);
    return;
  }
  sp::CallbackResult r = sp::parseCallback(server->arg("url").c_str(), state);
  switch (r.status) {
    case sp::CallbackResult::Ok:
      if (handler) handler(r.code, verifier);
      verifier.clear();  // an authorization code works only once
      status_msg = "正在完成登入…完成後 CYD 會自動切到播放畫面。";
      status_is_error = false;
      send_page(status_msg, false, 4);
      return;
    case sp::CallbackResult::StateMismatch:
      send_page("這是另一次登入的網址，請重新按「登入 Spotify」。", true);
      return;
    case sp::CallbackResult::AuthError:
      send_page("Spotify 拒絕了登入：" + r.error, true);
      return;
    default:
      send_page("看不出登入結果，請確認貼的是整串網址。", true);
      return;
  }
}
}  // namespace

void portal_start(AuthCodeHandler onCode) {
  handler = std::move(onCode);
  if (server) return;
  server.reset(new WebServer(80));
  server->on("/", HTTP_GET, handle_root);
  server->on("/clientid", HTTP_POST, handle_client_id);
  server->on("/login", HTTP_GET, handle_login);
  server->on("/callback", HTTP_POST, handle_callback);
  server->onNotFound(handle_root);
  server->begin();
  MDNS.begin("cyd");
  MDNS.addService("http", "tcp", 80);
  Serial.printf("[portal] started at %s (%s)\n", portal_url().c_str(), portal_ip_url().c_str());
}

void portal_stop() {
  if (!server) return;
  server->stop();
  server.reset();
  MDNS.end();
  verifier.clear();
  Serial.println("[portal] stopped");
}

void portal_loop() {
  if (server) server->handleClient();
}

bool portal_active() { return server != nullptr; }

void portal_set_status(const std::string& message, bool isError) {
  status_msg = message;
  status_is_error = isError;
}

std::string portal_url() { return "http://cyd.local"; }

std::string portal_ip_url() { return std::string("http://") + WiFi.localIP().toString().c_str(); }
