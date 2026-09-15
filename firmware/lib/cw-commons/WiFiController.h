#pragma once

#include "ImprovWiFiLibrary.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include "CWWebServer.h"
#include "StatusController.h"
#include <WiFiManager.h>
#include <NetGrace.h>

ImprovWiFi improvSerial(&Serial);

struct WiFiController
{
  // uint32_t, not long: see NetGrace.h on the millis() rollover.
  uint32_t elapsedTimeOffline = 0;
  // Read by main.cpp's loop to gate clockface->update(), so it stays. It is
  // explicitly false now; it had no initialiser at all.
  bool connectionSucessfulOnce = false;

  static void onImprovWiFiErrorCb(ImprovTypes::Error err)
  {
    ClockwiseWebServer::getInstance()->stopWebServer();
    StatusController::getInstance()->blink_led(2000, 3);
  }

  static void onImprovWiFiConnectedCb(const char *ssid, const char *password)
  {
    ClockwiseParams::getInstance()->load();
    ClockwiseParams::getInstance()->wifiSsid = String(ssid);
    ClockwiseParams::getInstance()->wifiPwd = String(password);
    ClockwiseParams::getInstance()->save();

    ClockwiseWebServer::getInstance()->startWebServer();

    if (MDNS.begin("clockwise"))
    {
      MDNS.addService("http", "tcp", 80);
    }
  }

  // The arithmetic lives in NetGrace.h so it can be host tested, because it was
  // wrong for months in the direction hardest to notice (clockwise#10): the
  // stamp that starts the five minute clock was guarded on
  // `!connectionSucessfulOnce`, which is false forever after the first
  // successful connect, so the clock stayed parked at the 0 the success branch
  // left it at and `millis() - 0 > 5 min` was true for any device up five
  // minutes. The FIRST dropped poll rebooted the wall. There was no grace at all.
  bool isConnected()
  {
    const bool online = improvSerial.isConnected();
    NetGraceResult g = netGrace(online, (uint32_t)millis(), elapsedTimeOffline);
    elapsedTimeOffline = g.offlineSinceMs;

    if (g.restart) {
      Serial.printf("[WiFi] offline for %lu ms, restarting\n",
                    (unsigned long)(millis() - g.offlineSinceMs));
      StatusController::getInstance()->forceRestart();
    }
    return online;
  }

  static void handleImprovWiFi()
  {
    improvSerial.handleSerial();
  }

  bool alternativeSetupMethod()
  {
    WiFiManager wifiManager;
    wifiManager.setConfigPortalTimeout(300); //Wait 5min to configure wifi via AP

    bool success = wifiManager.startConfigPortal("Clockwise-Wifi");

    if (success)
    {
      onImprovWiFiConnectedCb(WiFi.SSID().c_str(), WiFi.psk().c_str());
      Serial.printf("[WiFi] Connected via WiFiManager to %s, IP address %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
      connectionSucessfulOnce = success;
    }

    return success;
  }

  bool begin()
  {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    improvSerial.setDeviceInfo(ImprovTypes::ChipFamily::CF_ESP32, CW_FW_NAME, CW_FW_VERSION, "Clockwise");
    improvSerial.onImprovError(onImprovWiFiErrorCb);
    improvSerial.onImprovConnected(onImprovWiFiConnectedCb);

    ClockwiseParams::getInstance()->load();

    if (!ClockwiseParams::getInstance()->wifiSsid.isEmpty())
    {
      if (improvSerial.tryConnectToWifi(ClockwiseParams::getInstance()->wifiSsid.c_str(), ClockwiseParams::getInstance()->wifiPwd.c_str()))
      {
        connectionSucessfulOnce = true;
        ClockwiseWebServer::getInstance()->startWebServer();
        Serial.printf("[WiFi] Connected to %s, IP address %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
        return true;
      }
    }      

    StatusController::getInstance()->wifiConnectionFailed("Setup WiFi via AP");
    alternativeSetupMethod();

    StatusController::getInstance()->wifiConnectionFailed("WiFi Failed");
    return false;
  }
};
