#include <Arduino.h>
#include <sys/time.h>
#include <esp_sntp.h>
#include <ETH.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoJson.h>

// ---- Defaults ----
#define HOSTNAME            "esp32-ntp"
#define DEFAULT_NTP_SERVER  "pool.ntp.org"
#define DEFAULT_GMT_OFFSET  3600L
#define DEFAULT_DST_OFFSET  3600

const uint32_t NTP_POLL_INTERVAL_MS = 60000;

// ---- Mutable config (persisted in NVS) ----
char ntpServer[64];
long gmtOffset_sec;
int daylightOffset_sec;

// ---- Connection state ----
enum ConnState { CONN_NONE, CONN_ETH, CONN_WIFI };
ConnState connState = CONN_NONE;
volatile bool eth_has_ip = false;

WebServer httpServer(80);
Preferences prefs;

// ---- HTML UI ----
static const char HTML_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>ESP32 NTP Config</title>
  <style>
    body{font-family:sans-serif;max-width:480px;margin:40px auto;padding:0 20px}
    h1{font-size:1.4em}
    label{display:block;margin-top:14px;font-weight:bold;font-size:.9em}
    input{width:100%;padding:7px;box-sizing:border-box;margin-top:4px;border:1px solid #ccc;border-radius:4px}
    button{margin-top:18px;padding:9px 28px;background:#0066cc;color:#fff;border:none;cursor:pointer;border-radius:4px;font-size:1em}
    button:hover{background:#0055aa}
    .time{font-size:1.1em;color:#444;margin-bottom:18px;font-family:monospace}
    .api{margin-top:28px;padding-top:18px;border-top:1px solid #eee;font-size:.85em;color:#666}
    .api code{background:#f5f5f5;padding:2px 5px;border-radius:3px}
    .ok{color:green;margin-top:8px;display:none}
    .err{color:red;margin-top:8px;display:none}
  </style>
</head>
<body>
  <h1>ESP32 NTP Config</h1>
  <div class="time" id="time">—</div>
  <form id="form" method="POST" action="/api/config">
    <label>NTP Server</label>
    <input type="text" name="ntpServer" id="ntpServer" required>
    <label>GMT Offset (seconds, e.g. 3600 = UTC+1)</label>
    <input type="number" name="gmtOffset" id="gmtOffset" required>
    <label>DST Offset (seconds, 0 or 3600)</label>
    <input type="number" name="dstOffset" id="dstOffset" required>
    <button type="submit">Save &amp; Apply</button>
    <div class="ok" id="ok">Saved!</div>
    <div class="err" id="err">Error saving config.</div>
  </form>
  <div class="api">
    <b>REST API</b><br>
    <code>GET /api/config</code> — current config (JSON)<br>
    <code>POST /api/config</code> — update config (JSON body)<br>
    <code>GET /api/time</code> — current local time (JSON)
  </div>
  <script>
    function load(){
      fetch('/api/config').then(r=>r.json()).then(d=>{
        document.getElementById('ntpServer').value=d.ntpServer;
        document.getElementById('gmtOffset').value=d.gmtOffset;
        document.getElementById('dstOffset').value=d.dstOffset;
      });
    }
    function tick(){
      fetch('/api/time').then(r=>r.json()).then(d=>{
        document.getElementById('time').textContent=d.iso;
      }).catch(()=>{});
    }
    document.getElementById('form').addEventListener('submit',function(e){
      e.preventDefault();
      var body={
        ntpServer:document.getElementById('ntpServer').value,
        gmtOffset:parseInt(document.getElementById('gmtOffset').value),
        dstOffset:parseInt(document.getElementById('dstOffset').value)
      };
      fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(body)})
        .then(r=>{
          if(!r.ok) throw new Error();
          return r.json();
        }).then(()=>{
          var ok=document.getElementById('ok');
          ok.style.display='block';
          setTimeout(()=>ok.style.display='none',3000);
        }).catch(()=>{
          var err=document.getElementById('err');
          err.style.display='block';
          setTimeout(()=>err.style.display='none',3000);
        });
    });
    load();
    tick();
    setInterval(tick,1000);
  </script>
</body>
</html>
)rawliteral";

// ---- Config persistence ----
void loadConfig() {
    prefs.begin("ntpcfg", true);
    String srv = prefs.getString("ntpServer", DEFAULT_NTP_SERVER);
    strlcpy(ntpServer, srv.c_str(), sizeof(ntpServer));
    gmtOffset_sec = prefs.getLong("gmtOffset", DEFAULT_GMT_OFFSET);
    daylightOffset_sec = prefs.getInt("dstOffset", DEFAULT_DST_OFFSET);
    prefs.end();
}

void saveConfig() {
    prefs.begin("ntpcfg", false);
    prefs.putString("ntpServer", ntpServer);
    prefs.putLong("gmtOffset", gmtOffset_sec);
    prefs.putInt("dstOffset", daylightOffset_sec);
    prefs.end();
}

void applyNtpConfig() {
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    sntp_set_sync_interval(NTP_POLL_INTERVAL_MS);
    Serial.printf("NTP config: server=%s gmt=%lds dst=%ds\n",
                  ntpServer, gmtOffset_sec, daylightOffset_sec);
}

// ---- HTTP handlers ----
void handleRoot() {
    httpServer.send_P(200, "text/html", HTML_PAGE);
}

void sendConfigJson() {
    JsonDocument doc;
    doc["ntpServer"] = ntpServer;
    doc["gmtOffset"] = gmtOffset_sec;
    doc["dstOffset"] = daylightOffset_sec;
    String out;
    serializeJson(doc, out);
    httpServer.sendHeader("Access-Control-Allow-Origin", "*");
    httpServer.send(200, "application/json", out);
}

void handleGetConfig() {
    sendConfigJson();
}

void handleSetConfig() {
    String body = httpServer.arg("plain");
    String ct = httpServer.header("Content-Type");

    if (ct.indexOf("application/json") >= 0 && body.length() > 0) {
        JsonDocument doc;
        auto err = deserializeJson(doc, body);
        if (err) {
            httpServer.send(400, "application/json", "{\"error\":\"invalid JSON\"}");
            return;
        }
        if (!doc["ntpServer"].isNull())
            strlcpy(ntpServer, doc["ntpServer"].as<const char*>(), sizeof(ntpServer));
        if (!doc["gmtOffset"].isNull())
            gmtOffset_sec = doc["gmtOffset"].as<long>();
        if (!doc["dstOffset"].isNull())
            daylightOffset_sec = doc["dstOffset"].as<int>();
    } else {
        if (httpServer.hasArg("ntpServer"))
            strlcpy(ntpServer, httpServer.arg("ntpServer").c_str(), sizeof(ntpServer));
        if (httpServer.hasArg("gmtOffset"))
            gmtOffset_sec = httpServer.arg("gmtOffset").toInt();
        if (httpServer.hasArg("dstOffset"))
            daylightOffset_sec = httpServer.arg("dstOffset").toInt();
    }

    saveConfig();
    applyNtpConfig();
    sendConfigJson();
}

void handleGetTime() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    struct tm timeinfo;
    localtime_r(&tv.tv_sec, &timeinfo);

    char buf[40];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S%z", &timeinfo);

    JsonDocument doc;
    doc["iso"] = buf;
    doc["epoch"] = (long long)tv.tv_sec;
    doc["usec"] = (long)tv.tv_usec;
    String out;
    serializeJson(doc, out);
    httpServer.sendHeader("Access-Control-Allow-Origin", "*");
    httpServer.send(200, "application/json", out);
}

void setupHttpServer() {
    const char* hdrs[] = {"Content-Type", "Accept"};
    httpServer.collectHeaders(hdrs, 2);
    httpServer.on("/", HTTP_GET, handleRoot);
    httpServer.on("/api/config", HTTP_GET, handleGetConfig);
    httpServer.on("/api/config", HTTP_POST, handleSetConfig);
    httpServer.on("/api/time", HTTP_GET, handleGetTime);
    httpServer.begin();
    Serial.println("HTTP server on port 80");
}

// ---- NTP callback ----
void onNtpSync(struct timeval *tv) {
    Serial.printf("NTP sync: epoch=%lld adj=%.3fms mode=%s\n",
        (long long)tv->tv_sec,
        tv->tv_usec / 1000.0,
        sntp_get_sync_mode() == SNTP_SYNC_MODE_SMOOTH ? "smooth" : "step");
}

// ---- Network event handler (runs in WiFi task) ----
void onNetEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
    switch (event) {
        case ARDUINO_EVENT_ETH_CONNECTED:
            Serial.println("ETH link up");
            break;
        case ARDUINO_EVENT_ETH_GOT_IP:
            eth_has_ip = true;
            Serial.printf("ETH got IP: %s\n", ETH.localIP().toString().c_str());
            break;
        case ARDUINO_EVENT_ETH_DISCONNECTED:
            eth_has_ip = false;
            Serial.println("ETH link down");
            break;
        default:
            break;
    }
}

void printLocalTime() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    struct tm timeinfo;
    gmtime_r(&tv.tv_sec, &timeinfo);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &timeinfo);
    const char* iface = (connState == CONN_ETH) ? "ETH" :
                        (connState == CONN_WIFI) ? "WiFi" : "NONE";
    Serial.printf("%s.%06ldZ [%s]\n", buf, (long)tv.tv_usec, iface);
}

// ---- Non-blocking connection manager ----
// WiFi radio only starts when ETH link is physically down for ETH_GRACE_MS.
// IP loss alone (DHCP renewal) never triggers WiFi — avoids RF interference.
void manageConnection() {
    static unsigned long ethLinkLostAt = 0;
    static bool wifiStarted = false;
    static unsigned long lastWifiRetry = 0;
    static bool ethWaitLogged = false;
    const unsigned long ETH_GRACE_MS  = 10000;  // link must be down 10s before WiFi starts
    const unsigned long WIFI_RETRY_MS = 30000;  // retry WiFi.begin() at most every 30s

    bool eth_link = ETH.linkUp();
    bool wifi_ok  = (WiFi.status() == WL_CONNECTED);

    switch (connState) {
        case CONN_ETH:
            if (!eth_link) {
                if (ethLinkLostAt == 0) {
                    ethLinkLostAt = millis();
                    Serial.println("ETH link down, grace period...");
                } else if (millis() - ethLinkLostAt > ETH_GRACE_MS) {
                    Serial.println("ETH gone, failing over to WiFi");
                    ethLinkLostAt = 0;
                    wifiStarted = false;
                    ethWaitLogged = false;
                    connState = CONN_NONE;
                }
            } else {
                ethLinkLostAt = 0;  // link up; IP loss alone = DHCP renewal, ignore
            }
            break;

        case CONN_WIFI:
            if (eth_has_ip) {
                Serial.printf("ETH restored, switching back. ETH IP: %s\n",
                              ETH.localIP().toString().c_str());
                WiFi.disconnect(false);  // keep creds for next failover
                wifiStarted = false;
                connState = CONN_ETH;
            } else if (!wifi_ok) {
                Serial.println("WiFi lost");
                wifiStarted = false;
                connState = CONN_NONE;
            }
            break;

        case CONN_NONE:
            if (eth_has_ip) {
                if (wifiStarted) {
                    WiFi.disconnect(false);
                    wifiStarted = false;
                }
                ethWaitLogged = false;
                connState = CONN_ETH;
                Serial.printf("Connected via ETH: %s\n", ETH.localIP().toString().c_str());
            } else if (wifi_ok) {
                ethWaitLogged = false;
                connState = CONN_WIFI;
                Serial.printf("Connected via WiFi: %s\n", WiFi.localIP().toString().c_str());
            } else if (eth_link) {
                // Physical link present but no IP — DHCP in progress, do not touch WiFi radio
                if (!ethWaitLogged) {
                    Serial.println("ETH link up, waiting for DHCP...");
                    ethWaitLogged = true;
                }
            } else if (!wifiStarted || millis() - lastWifiRetry > WIFI_RETRY_MS) {
                // Link definitively down — safe to start WiFi radio
                Serial.println(wifiStarted ? "Retrying WiFi..." : "Starting WiFi...");
                WiFi.begin();
                wifiStarted = true;
                lastWifiRetry = millis();
            }
            break;
    }
}

void setup() {
    Serial.begin(2000000);
    delay(1000);
    Serial.println("\nESP32 NTP started");

    loadConfig();
    Serial.printf("Config loaded: server=%s gmt=%lds dst=%ds\n",
                  ntpServer, gmtOffset_sec, daylightOffset_sec);

    // Register event handler before bringing up interfaces
    WiFi.onEvent(onNetEvent);

    // Ensure WiFi credentials exist in NVS.
    // autoConnect connects immediately if stored creds work; otherwise opens
    // captive portal AP "esp32-ntp" and blocks until user configures WiFi.
    Serial.println("Checking WiFi credentials...");
    WiFiManager wifiManager;
    wifiManager.setHostname(HOSTNAME);
    wifiManager.autoConnect(HOSTNAME);
    Serial.println("WiFi credentials OK. IP: " + WiFi.localIP().toString());
    connState = CONN_WIFI;

    // Start Ethernet — prefer it over WiFi if available
    Serial.println("Starting Ethernet...");
    ETH.setHostname(HOSTNAME);
    ETH.begin();
    ETH.enableIpV6();

    Serial.print("Waiting for Ethernet (10s)");
    unsigned long eth_start = millis();
    while (!eth_has_ip && millis() - eth_start < 10000) {
        delay(500);
        Serial.print(".");
    }
    Serial.println();

    if (eth_has_ip) {
        Serial.println("Ethernet connected: " + ETH.localIP().toString());
        WiFi.disconnect(false);  // keep creds, go dark until needed
        connState = CONN_ETH;
    } else {
        Serial.println("Ethernet not available, staying on WiFi.");
        connState = CONN_WIFI;
    }

    MDNS.begin(HOSTNAME);
    Serial.printf("mDNS: %s.local\n", HOSTNAME);

    setupHttpServer();

    esp_sntp_set_sync_mode(SNTP_SYNC_MODE_SMOOTH);
    sntp_set_time_sync_notification_cb(onNtpSync);
    applyNtpConfig();

    // Wait for first NTP sync, printing time output throughout
    Serial.println("Wait for time sync...");
    struct tm timeinfo;
    while (!getLocalTime(&timeinfo)) {
        printLocalTime();
        delay(500);
    }
    Serial.println("Time syncronized");
}

void loop() {
    httpServer.handleClient();
    manageConnection();
    printLocalTime();
    delay(200);
}
