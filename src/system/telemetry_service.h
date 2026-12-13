#pragma once

class ConfigService;
class HttpClient;
class DisplayConnection;

class TelemetryService {
public:
  void maybeSend(const ConfigService& config, HttpClient& httpClient, const DisplayConnection& displayConnection);

private:
  bool m_sent = false;
};
