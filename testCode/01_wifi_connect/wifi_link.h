// Wi-Fi 연결 계층.
// 웹 서버 코드는 이 헤더만 사용한다. 다른 보드로 옮길 때는 wifi_link.cpp만 교체한다.
#pragma once

#include <Arduino.h>
#include <vector>

enum class LinkState { Idle, Connecting, Connected, Failed };
enum class LinkError { None, WrongPassword, NotFound, Timeout };

struct WifiNetwork {
  String ssid;
  int rssi;
  bool secured;
};

namespace wifiLink {

// 저장된 Wi-Fi가 있으면 연결을 시도하고, 없으면 설정용 Wi-Fi(AP)를 켠다.
void begin(const char *apName, const char *apPassword);
void loop();

// 연결은 loop()에서 진행된다. 성공했을 때만 이름과 비밀번호를 저장한다.
void requestConnect(const String &ssid, const String &password);
// 저장된 Wi-Fi를 지우고 설정용 Wi-Fi로 돌아간다.
void requestForget();

// 연결 시도 중이면 false를 돌려준다.
bool startScan();
bool isScanning();
const std::vector<WifiNetwork> &networks();

LinkState state();
LinkError error();
String ssid();
String ip();
int rssi();

bool portalActive();
String portalIp();

}  // namespace wifiLink
