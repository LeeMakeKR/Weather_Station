// wifi_link.h의 ESP32(Arduino core 3.x) 구현.
#include "wifi_link.h"

#include <DNSServer.h>
#include <Preferences.h>
#include <WiFi.h>

namespace {

constexpr uint32_t CONNECT_TIMEOUT_MS = 20000;
// 연결 요청에 대한 HTTP 응답이 휴대폰에 도착할 시간을 준다.
constexpr uint32_t REQUEST_DELAY_MS = 500;
// 연결 성공 후 휴대폰이 새 IP를 읽을 수 있도록 AP를 잠시 유지한다.
constexpr uint32_t PORTAL_LINGER_MS = 60000;

constexpr char PREF_NAMESPACE[] = "wifi";
constexpr char PREF_SSID[] = "ssid";
constexpr char PREF_PASSWORD[] = "pass";

enum class Request { None, Connect, Forget };

DNSServer dns;
String apName;
String apPassword;
bool portalOn = false;
bool portalClosing = false;
uint32_t portalCloseStart = 0;

LinkState linkState = LinkState::Idle;
LinkError linkError = LinkError::None;
String targetSsid;
String targetPassword;
bool attempting = false;
uint32_t attemptStart = 0;

Request request = Request::None;
uint32_t requestTime = 0;

bool scanRunning = false;
std::vector<WifiNetwork> scanResult;

// Wi-Fi 이벤트는 다른 태스크에서 실행되므로 플래그만 기록한다.
volatile bool gotIp = false;
volatile bool sawAuthError = false;
volatile bool sawNotFound = false;

void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    gotIp = true;
  } else if (event == ARDUINO_EVENT_WIFI_STA_LOST_IP) {
    gotIp = false;
  } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    gotIp = false;
    switch (info.wifi_sta_disconnected.reason) {
      case WIFI_REASON_AUTH_FAIL:
      case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
      case WIFI_REASON_HANDSHAKE_TIMEOUT:
      case WIFI_REASON_MIC_FAILURE:
        sawAuthError = true;
        break;
      case WIFI_REASON_NO_AP_FOUND:
        sawNotFound = true;
        break;
      default:
        break;
    }
  }
}

void openPortal() {
  portalClosing = false;
  if (portalOn) return;

  WiFi.mode(WIFI_AP_STA);
  if (!WiFi.softAP(apName.c_str(), apPassword.length() ? apPassword.c_str() : nullptr)) {
    Serial.println("[AP] 설정용 Wi-Fi를 켜지 못했습니다");
    return;
  }
  // 모든 도메인을 본체 IP로 응답해 휴대폰에 설정 페이지가 자동으로 뜨게 한다.
  dns.start(53, "*", WiFi.softAPIP());
  portalOn = true;
  Serial.printf("[AP] Wi-Fi '%s' 접속 후 http://%s 열기\n", apName.c_str(), WiFi.softAPIP().toString().c_str());
}

void closePortal() {
  portalClosing = false;
  if (!portalOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  portalOn = false;
  Serial.println("[AP] 설정용 Wi-Fi를 껐습니다");
}

void startAttempt() {
  Serial.printf("[STA] '%s' 연결 시도\n", targetSsid.c_str());
  WiFi.disconnect(false, false, 1000);
  gotIp = false;
  sawAuthError = false;
  sawNotFound = false;

  linkState = LinkState::Connecting;
  linkError = LinkError::None;
  attempting = true;
  attemptStart = millis();
  WiFi.setAutoReconnect(true);
  WiFi.begin(targetSsid.c_str(), targetPassword.length() ? targetPassword.c_str() : nullptr);
}

void saveCredentials() {
  Preferences prefs;
  if (!prefs.begin(PREF_NAMESPACE, false)) {
    Serial.println("[저장] 내부 저장소를 열지 못했습니다");
    return;
  }
  if (prefs.getString(PREF_SSID, "") != targetSsid) prefs.putString(PREF_SSID, targetSsid);
  if (prefs.getString(PREF_PASSWORD, "") != targetPassword) prefs.putString(PREF_PASSWORD, targetPassword);
  prefs.end();
}

void clearCredentials() {
  Preferences prefs;
  if (prefs.begin(PREF_NAMESPACE, false)) {
    prefs.clear();
    prefs.end();
  }
}

void finishSuccess() {
  attempting = false;
  linkState = LinkState::Connected;
  saveCredentials();
  Serial.printf("[STA] 연결 성공: http://%s (신호 %d dBm)\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  if (portalOn) {
    portalClosing = true;
    portalCloseStart = millis();
  }
}

void finishFailure() {
  attempting = false;
  linkState = LinkState::Failed;
  if (sawAuthError) {
    linkError = LinkError::WrongPassword;
  } else if (sawNotFound) {
    linkError = LinkError::NotFound;
  } else {
    linkError = LinkError::Timeout;
  }
  // 재시도를 멈춰야 다시 검색할 수 있고 AP도 안정적으로 유지된다.
  WiFi.setAutoReconnect(false);
  WiFi.disconnect();
  Serial.printf("[STA] 연결 실패: %s\n", linkError == LinkError::WrongPassword ? "비밀번호 확인 필요"
                                         : linkError == LinkError::NotFound   ? "Wi-Fi를 찾을 수 없음"
                                                                              : "시간 초과");
  openPortal();
  // 저장된 Wi-Fi로 부팅했다가 실패한 경우에는 아직 검색한 목록이 없다.
  if (scanResult.empty()) wifiLink::startScan();
}

void collectScan() {
  const int count = WiFi.scanComplete();
  if (count == WIFI_SCAN_RUNNING) return;
  scanRunning = false;
  if (count < 0) {
    Serial.println("[검색] 실패");
    return;
  }

  scanResult.clear();
  for (int i = 0; i < count; i++) {
    const String name = WiFi.SSID(i);
    if (name.isEmpty()) continue;  // 숨겨진 네트워크는 직접 입력으로 처리한다.

    // 공유기가 여러 대면 같은 이름이 반복되므로 신호가 강한 하나만 남긴다.
    bool duplicate = false;
    for (WifiNetwork &known : scanResult) {
      if (known.ssid == name) {
        if (WiFi.RSSI(i) > known.rssi) known.rssi = WiFi.RSSI(i);
        duplicate = true;
        break;
      }
    }
    if (!duplicate) scanResult.push_back({name, (int)WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
  }
  WiFi.scanDelete();
  Serial.printf("[검색] Wi-Fi %u개\n", (unsigned)scanResult.size());
}

}  // namespace

namespace wifiLink {

void begin(const char *name, const char *password) {
  apName = name;
  apPassword = password;

  WiFi.persistent(false);  // 저장은 성공한 값만 Preferences에 직접 한다.
  WiFi.onEvent(onWifiEvent);
  WiFi.mode(WIFI_STA);

  Preferences prefs;
  // 첫 부팅에는 저장 공간이 없으므로 쓰기 모드로 열어 만들어 둔다.
  if (prefs.begin(PREF_NAMESPACE, false)) {
    targetSsid = prefs.getString(PREF_SSID, "");
    targetPassword = prefs.getString(PREF_PASSWORD, "");
    prefs.end();
  }

  if (targetSsid.length()) {
    startAttempt();
  } else {
    Serial.println("[STA] 저장된 Wi-Fi 없음");
    openPortal();
    startScan();
  }
}

void loop() {
  if (scanRunning) collectScan();

  // 검색 중에는 연결을 시작할 수 없으므로 검색이 끝날 때까지 기다린다.
  if (request != Request::None && !scanRunning && millis() - requestTime >= REQUEST_DELAY_MS) {
    const Request current = request;
    request = Request::None;
    if (current == Request::Forget) {
      clearCredentials();
      attempting = false;
      targetSsid = "";
      targetPassword = "";
      linkState = LinkState::Idle;
      linkError = LinkError::None;
      WiFi.setAutoReconnect(false);
      WiFi.disconnect();
      Serial.println("[저장] Wi-Fi 정보를 지웠습니다");
      openPortal();
      startScan();
    } else {
      openPortal();  // 공유기 쪽에서 접속해 바꾸다 실패해도 다시 들어올 수 있게 한다.
      startAttempt();
    }
    return;
  }

  if (attempting) {
    if (gotIp) {
      finishSuccess();
    } else if (millis() - attemptStart >= CONNECT_TIMEOUT_MS) {
      finishFailure();
    }
  } else if (request == Request::None) {
    // 연결된 뒤 끊기면 재연결은 WiFi 라이브러리가 맡고, 여기서는 상태만 갱신한다.
    if (linkState == LinkState::Connected && !gotIp) {
      linkState = LinkState::Connecting;
      Serial.println("[STA] 연결 끊김, 재연결 중");
    } else if (linkState == LinkState::Connecting && gotIp) {
      linkState = LinkState::Connected;
      Serial.printf("[STA] 재연결됨: http://%s\n", WiFi.localIP().toString().c_str());
    }
  }

  if (portalClosing && linkState == LinkState::Connected && millis() - portalCloseStart >= PORTAL_LINGER_MS) {
    closePortal();
  }
}

void requestConnect(const String &ssid, const String &password) {
  targetSsid = ssid;
  targetPassword = password;
  request = Request::Connect;
  requestTime = millis();
  attempting = false;
  portalClosing = false;
  // 휴대폰이 곧바로 상태를 물어도 이전 결과가 보이지 않게 한다.
  linkState = LinkState::Connecting;
  linkError = LinkError::None;
}

void requestForget() {
  request = Request::Forget;
  requestTime = millis();
}

bool startScan() {
  if (scanRunning) return true;
  if (attempting || request != Request::None) return false;
  WiFi.scanDelete();
  scanRunning = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
  return scanRunning;
}

bool isScanning() { return scanRunning; }
const std::vector<WifiNetwork> &networks() { return scanResult; }

LinkState state() { return linkState; }
LinkError error() { return linkError; }
String ssid() { return targetSsid; }
String ip() { return linkState == LinkState::Connected ? WiFi.localIP().toString() : String(); }
int rssi() { return linkState == LinkState::Connected ? WiFi.RSSI() : 0; }

bool portalActive() { return portalOn; }
String portalIp() { return WiFi.softAPIP().toString(); }

}  // namespace wifiLink
