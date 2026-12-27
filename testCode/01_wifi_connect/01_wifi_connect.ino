// 테스트 1: 휴대폰 웹페이지로 집 Wi-Fi에 접속하기
//
// 저장된 Wi-Fi가 없으면 본체가 'WeatherStation' Wi-Fi를 켠다.
// 휴대폰으로 접속해 http://192.168.4.1 에서 집 Wi-Fi를 고르면 연결 후 새 IP를 보여준다.
// 사용법: README.md

#include <WebServer.h>

#include "web_page.h"
#include "wifi_link.h"

const char AP_NAME[] = "WeatherStation";
const char AP_PASSWORD[] = "";  // 비워 두면 비밀번호 없음. 넣을 때는 8자 이상.

WebServer server(80);

String jsonString(const String &text) {
  String out = "\"";
  for (size_t i = 0; i < text.length(); i++) {
    const char c = text[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if ((uint8_t)c < 0x20) {
      char escaped[7];
      snprintf(escaped, sizeof(escaped), "\\u%04x", (uint8_t)c);
      out += escaped;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

const char *stateName() {
  switch (wifiLink::state()) {
    case LinkState::Connecting: return "connecting";
    case LinkState::Connected: return "connected";
    case LinkState::Failed: return "failed";
    default: return "idle";
  }
}

const char *errorName() {
  switch (wifiLink::error()) {
    case LinkError::WrongPassword: return "password";
    case LinkError::NotFound: return "notfound";
    case LinkError::Timeout: return "timeout";
    default: return "";
  }
}

void sendJson(int code, const String &body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", body);
}

void handlePage() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", WEB_PAGE);
}

void handleStatus() {
  String body = "{\"state\":";
  body += jsonString(stateName());
  body += ",\"error\":" + jsonString(errorName());
  body += ",\"ssid\":" + jsonString(wifiLink::ssid());
  body += ",\"ip\":" + jsonString(wifiLink::ip());
  body += ",\"rssi\":" + String(wifiLink::rssi());
  body += ",\"ap\":" + String(wifiLink::portalActive() ? "true" : "false");
  body += ",\"apName\":" + jsonString(AP_NAME) + "}";
  sendJson(200, body);
}

void handleNetworks() {
  String body = "{\"scanning\":";
  body += wifiLink::isScanning() ? "true" : "false";
  body += ",\"networks\":[";
  bool first = true;
  for (const WifiNetwork &network : wifiLink::networks()) {
    if (!first) body += ",";
    first = false;
    body += "{\"ssid\":" + jsonString(network.ssid);
    body += ",\"rssi\":" + String(network.rssi);
    body += ",\"secured\":" + String(network.secured ? "true" : "false") + "}";
  }
  sendJson(200, body + "]}");
}

void handleScan() {
  if (wifiLink::startScan()) {
    sendJson(202, "{\"ok\":true}");
  } else {
    sendJson(409, "{\"message\":\"지금은 검색할 수 없습니다. 잠시 후 다시 시도하세요.\"}");
  }
}

void handleConnect() {
  const String ssid = server.arg("ssid");
  const String password = server.arg("password");
  if (ssid.isEmpty() || ssid.length() > 32) {
    sendJson(400, "{\"message\":\"Wi-Fi 이름을 확인하세요.\"}");
    return;
  }
  if (password.length() && (password.length() < 8 || password.length() > 63)) {
    sendJson(400, "{\"message\":\"비밀번호는 8자 이상 63자 이하입니다.\"}");
    return;
  }
  wifiLink::requestConnect(ssid, password);
  sendJson(202, "{\"ok\":true}");
}

void handleForget() {
  wifiLink::requestForget();
  sendJson(202, "{\"ok\":true}");
}

void handleNotFound() {
  if (wifiLink::portalActive()) {
    // 휴대폰의 인터넷 확인 요청을 설정 페이지로 돌려 자동으로 뜨게 한다.
    server.sendHeader("Location", "http://" + wifiLink::portalIp() + "/");
    server.send(302, "text/plain", "");
  } else {
    server.send(404, "text/plain", "Not found");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);  // USB 시리얼 모니터가 붙을 시간
  Serial.println("\n=== 테스트 1: Wi-Fi 접속 ===");

  wifiLink::begin(AP_NAME, AP_PASSWORD);

  server.on("/", HTTP_GET, handlePage);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/networks", HTTP_GET, handleNetworks);
  server.on("/api/scan", HTTP_POST, handleScan);
  server.on("/api/connect", HTTP_POST, handleConnect);
  server.on("/api/forget", HTTP_POST, handleForget);
  server.onNotFound(handleNotFound);
  server.begin();
}

void loop() {
  wifiLink::loop();
  server.handleClient();
  delay(2);
}
