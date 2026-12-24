#include <WiFi.h>
#include <WebServer.h>
#include "DHT.h"
#include "time.h"

// Wi-Fi settings
const char* ssid = "ENTERYOURSSID";
const char* password = "SSIDPASSWORD";

WebServer server(80);

// DHT11 settings
#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

// NTP time server settings (Swedish time with DST)
const char* ntpServer = "pool.ntp.org";
const long   gmtOffset_sec = 3600;
const int    daylightOffset_sec = 3600;

// Sensor value variables
float humidity = 0.0;
float temperature = 0.0;
unsigned long previousMillis = 0;
const long interval = 3000; // Read live data every 3 seconds

// Min/Max statistics variables
float maxTemp = -999.0;
float minTemp = 999.0;

// ====================================================================
// LIVE HISTORY (Last 15 readings)
// ====================================================================
const int MAX_LIVE_HISTORY = 15;
float tempLiveHistory[MAX_LIVE_HISTORY];
float humLiveHistory[MAX_LIVE_HISTORY];
// Store hours, minutes, and seconds as integers instead of String to save RAM
int liveTimeHour[MAX_LIVE_HISTORY];
int liveTimeMin[MAX_LIVE_HISTORY];
int liveTimeSec[MAX_LIVE_HISTORY];
int liveCounter = 0;

// ====================================================================
// 24-HOUR CHARTS (Per-minute averages, max 1440 minutes per day)
// ====================================================================
const int MAX_24H_HISTORY = 1440;
float temp24hHistory[MAX_24H_HISTORY];
float hum24hHistory[MAX_24H_HISTORY];
// Store hour and minute as compact 'short' values instead of 'String' objects
short history24hHour[MAX_24H_HISTORY];
short history24hMin[MAX_24H_HISTORY];
int history24hCounter = 0;

// Variables for calculating per-minute averages
unsigned long lastMinuteMillis = 0;
float tempMinutSumma = 0.0;
float humMinutSumma = 0.0;
int minutMätningarAntal = 0;

// Helper function to get current clock time (HH:MM:SS)
String getClockTime() {
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    return "00:00:00";
  }
  char timeBuffer[10];
  strftime(timeBuffer, sizeof(timeBuffer), "%H:%M:%S", &timeinfo);
  return String(timeBuffer);
}

// Helper function to get short clock time (HH:MM) for the 24h chart
String getClockTimeShort() {
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    return "00:00";
  }
  char timeBuffer[6];
  strftime(timeBuffer, sizeof(timeBuffer), "%H:%M", &timeinfo);
  return String(timeBuffer);
}

// Reset all data
void resetAllData() {
  maxTemp = -999.0;
  minTemp = 999.0;
  liveCounter = 0;
  history24hCounter = 0;
  tempMinutSumma = 0.0;
  humMinutSumma = 0.0;
  minutMätningarAntal = 0;
  if (!isnan(temperature) && !isnan(humidity)) {
    maxTemp = temperature;
    minTemp = temperature;
  }
  Serial.println("All measurement history and statistics have been reset!");
}

// Append to live history
void addToLiveHistory(float t, float h) {
  if (isnan(t) || isnan(h)) return;

  if (t > maxTemp) maxTemp = t;
  if (t < minTemp) minTemp = t;

  struct tm timeinfo;
  int hh = 0, mm = 0, ss = 0;
  if (getLocalTime(&timeinfo)) {
    hh = timeinfo.tm_hour;
    mm = timeinfo.tm_min;
    ss = timeinfo.tm_sec;
  }

  if (liveCounter < MAX_LIVE_HISTORY) {
    tempLiveHistory[liveCounter] = t;
    humLiveHistory[liveCounter] = h;
    liveTimeHour[liveCounter] = hh;
    liveTimeMin[liveCounter] = mm;
    liveTimeSec[liveCounter] = ss;
    liveCounter++;
  } else {
    for (int i = 0; i < MAX_LIVE_HISTORY - 1; i++) {
      tempLiveHistory[i] = tempLiveHistory[i + 1];
      humLiveHistory[i] = humLiveHistory[i + 1];
      liveTimeHour[i] = liveTimeHour[i + 1];
      liveTimeMin[i] = liveTimeMin[i + 1];
      liveTimeSec[i] = liveTimeSec[i + 1];
    }
    tempLiveHistory[MAX_LIVE_HISTORY - 1] = t;
    humLiveHistory[MAX_LIVE_HISTORY - 1] = h;
    liveTimeHour[MAX_LIVE_HISTORY - 1] = hh;
    liveTimeMin[MAX_LIVE_HISTORY - 1] = mm;
    liveTimeSec[MAX_LIVE_HISTORY - 1] = ss;
  }
}

// Append to 24-hour history (per-minute average)
void addTo24hHistory(float t, float h) {
  struct tm timeinfo;
  short hh = 0, mm = 0;
  if (getLocalTime(&timeinfo)) {
    hh = (short)timeinfo.tm_hour;
    mm = (short)timeinfo.tm_min;
  }

  if (history24hCounter < MAX_24H_HISTORY) {
    temp24hHistory[history24hCounter] = t;
    hum24hHistory[history24hCounter] = h;
    history24hHour[history24hCounter] = hh;
    history24hMin[history24hCounter] = mm;
    history24hCounter++;
  } else {
    for (int i = 0; i < MAX_24H_HISTORY - 1; i++) {
      temp24hHistory[i] = temp24hHistory[i + 1];
      hum24hHistory[i] = hum24hHistory[i + 1];
      history24hHour[i] = history24hHour[i + 1];
      history24hMin[i] = history24hMin[i + 1];
    }
    temp24hHistory[MAX_24H_HISTORY - 1] = t;
    hum24hHistory[MAX_24H_HISTORY - 1] = h;
    history24hHour[MAX_24H_HISTORY - 1] = hh;
    history24hMin[MAX_24H_HISTORY - 1] = mm;
  }
}

// Handle web UI (HTML, CSS, JS)
void handleRoot() {
  String html = "<!DOCTYPE html><html lang='en'>";
  html += "<head><meta name='viewport' content='width=device-width, initial-scale=1' charset='UTF-8'>";
  html += "<title>Jarvis Dashboard v2</title>";
  html += "<script src='https://cdn.jsdelivr.net/npm/chart.js'></script>";
  
  html += "<style>";
  html += "  body { font-family: 'Segoe UI', sans-serif; background: linear-gradient(135deg, #0f172a, #1e293b); color: #f8fafc; margin: 0; padding: 20px; display: flex; flex-direction: column; align-items: center; min-height: 100vh; }";
  html += "  .dashboard { width: 100%; max-width: 950px; }";
  html += "  .header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 25px; flex-wrap: wrap; gap: 15px; }";
  html += "  .header h1 { margin: 0; color: #38bdf8; font-size: 2rem; }";
  html += "  .header p { margin: 5px 0 0 0; color: #94a3b8; }";
  html += "  .btn-reset { background: #ef4444; color: white; border: none; padding: 10px 20px; font-weight: 600; border-radius: 8px; cursor: pointer; transition: background 0.2s; }";
  html += "  .btn-reset:hover { background: #dc2626; }";
  html += "  .grid-2 { display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 20px; margin-bottom: 20px; }";
  html += "  .card { background: rgba(30, 41, 59, 0.7); backdrop-filter: blur(10px); border: 1px solid rgba(255,255,255,0.08); padding: 20px; border-radius: 16px; box-shadow: 0 10px 30px rgba(0,0,0,0.2); }";
  html += "  .main-val { display: flex; align-items: center; }";
  html += "  .icon { font-size: 2.5rem; margin-right: 15px; }";
  html += "  .label { font-size: 0.8rem; text-transform: uppercase; color: #94a3b8; letter-spacing: 1px; margin-bottom: 5px; }";
  html += "  .value { font-size: 1.8rem; font-weight: 700; }";
  html += "  .temp-text { color: #f97316; } .hum-text { color: #38bdf8; }";
  html += "  .stats { display: flex; justify-content: space-between; margin-top: 10px; padding-top: 10px; border-top: 1px solid rgba(255,255,255,0.05); font-size: 0.85rem; color: #94a3b8; }";
  html += "  .chart-container { position: relative; width: 100%; height: 220px; margin-top: 5px; }";
  html += "  .error-msg { background: #7f1d1d; border: 1px solid #dc2626; padding: 12px; border-radius: 12px; text-align: center; color: #fca5a5; display: none; width: 100%; margin-bottom: 20px; box-sizing: border-box; }";
  html += "</style>";
  html += "</head><body>";
  
  html += "<div class='dashboard'>";
  html += "  <div class='header'>";
  html += "    <div><h1>Jarvis Centralen</h1><p>4-Chart Climate System &amp; Daily Analysis</p></div>";
  html += "    <button class='btn-reset' onclick='resetData()'>Reset History</button>";
  html += "  </div>";
  
  html += "  <div id='error' class='error-msg'>⚠️ No connection to the DHT11 sensor!</div>";
  
  html += "  <div class='grid-2'>";
  html += "    <div class='card'>";
  html += "      <div class='main-val'><div class='icon'>🌡️</div><div><div class='label'>Live Temp</div><div class='value temp-text' id='temp'>--.- °C</div></div></div>";
  html += "      <div class='stats'><span>Min: <b id='minTemp'>--.-</b>°C</span><span>Max: <b id='maxTemp'>--.-</b>°C</span></div>";
  html += "    </div>";
  html += "    <div class='card'>";
  html += "      <div class='main-val'><div class='icon'>💧</div><div><div class='label'>Live Humidity</div><div class='value hum-text' id='hum'>-- %</div></div></div>";
  html += "      <div class='stats'><span>Time: <b id='sysTime'>00:00:00</b></span></div>";
  html += "    </div>";
  html += "  </div>";

  html += "  <div class='label' style='margin: 15px 0 5px 5px;'>Live History (3s interval)</div>";
  html += "  <div class='grid-2' style='margin-bottom: 25px;'>";
  html += "    <div class='card'><div class='label'>Live Temperature (°C)</div><div class='chart-container'><canvas id='liveTempChart'></canvas></div></div>";
  html += "    <div class='card'><div class='label'>Live Humidity (%)</div><div class='chart-container'><canvas id='liveHumChart'></canvas></div></div>";
  html += "  </div>";

  html += "  <div class='label' style='margin: 15px 0 5px 5px;'>Daily Analysis (Per-minute averages over 24 hours)</div>";
  html += "  <div class='grid-2'>";
  html += "    <div class='card'><div class='label'>24h Avg Temp (°C)</div><div class='chart-container'><canvas id='chart24hTemp'></canvas></div></div>";
  html += "    <div class='card'><div class='label'>24h Avg Humidity (%)</div><div class='chart-container'><canvas id='chart24hHum'></canvas></div></div>";
  html += "  </div>";

  html += "</div>";

  html += "<script>";
  html += "  const chartOptions = () => ({";
  html += "    responsive: true, maintainAspectRatio: false,";
  html += "    scales: { y: { type: 'linear', grid: { color: 'rgba(255,255,255,0.04)' } }, x: { grid: { display: false } } },";
  html += "    plugins: { legend: { display: false } }";
  html += "  });";

  html += "  const liveTemp = new Chart(document.getElementById('liveTempChart').getContext('2d'), { type: 'line', data: { labels: [], datasets: [{ data: [], borderColor: '#f97316', backgroundColor: 'rgba(249,115,22,0.05)', tension: 0.2, fill: true }] }, options: chartOptions() });";
  html += "  const liveHum = new Chart(document.getElementById('liveHumChart').getContext('2d'), { type: 'line', data: { labels: [], datasets: [{ data: [], borderColor: '#38bdf8', backgroundColor: 'rgba(56,189,248,0.05)', tension: 0.2, fill: true }] }, options: chartOptions() });";
  html += "  const temp24h = new Chart(document.getElementById('chart24hTemp').getContext('2d'), { type: 'line', data: { labels: [], datasets: [{ data: [], borderColor: '#ea580c', backgroundColor: 'rgba(234,88,12,0.05)', tension: 0.3, fill: true }] }, options: chartOptions() });";
  html += "  const hum24h = new Chart(document.getElementById('chart24hHum').getContext('2d'), { type: 'line', data: { labels: [], datasets: [{ data: [], borderColor: '#0284c7', backgroundColor: 'rgba(2,132,199,0.05)', tension: 0.3, fill: true }] }, options: chartOptions() });";

  html += "  function updateDashboard() {";
  html += "    fetch('/data').then(res => res.json()).then(data => {";
  html += "      if(data.error) { document.getElementById('error').style.display = 'block'; return; }";
  html += "      document.getElementById('error').style.display = 'none';";
  html += "      document.getElementById('temp').innerText = data.currentTemp.toFixed(1) + ' °C';";
  html += "      document.getElementById('hum').innerText = Math.round(data.currentHum) + ' %';";
  html += "      document.getElementById('maxTemp').innerText = data.maxTemp.toFixed(1);";
  html += "      document.getElementById('minTemp').innerText = data.minTemp.toFixed(1);";
  html += "      document.getElementById('sysTime').innerText = data.sysTime;";
  
  html += "      liveTemp.data.labels = data.live.times; liveTemp.data.datasets[0].data = data.live.temps; liveTemp.update('none');";
  html += "      liveHum.data.labels = data.live.times; liveHum.data.datasets[0].data = data.live.hums; liveHum.update('none');";
  
  html += "      temp24h.data.labels = data.history24h.times; temp24h.data.datasets[0].data = data.history24h.temps; temp24h.update('none');";
  html += "      hum24h.data.labels = data.history24h.times; hum24h.data.datasets[0].data = data.history24h.hums; hum24h.update('none');";
  html += "    }).catch(() => document.getElementById('error').style.display = 'block');";
  html += "  }";

  html += "  function resetData() {";
  html += "    if(confirm('Are you sure you want to clear all history and statistics?')) {";
  html += "      fetch('/reset').then(() => updateDashboard());";
  html += "    }";
  html += "  }";

  html += "  setInterval(updateDashboard, 3000);";
  html += "  updateDashboard();";
  html += "</script>";
  
  html += "</body></html>";
  server.send(200, "text/html", html);
}

// Send JSON data payload, formatting timestamps on the fly to save RAM
void handleData() {
  String json = "{";
  if (isnan(humidity) || isnan(temperature)) {
    json += "\"error\": true";
  } else {
    json += "\"error\": false,";
    json += "\"currentTemp\": " + String(temperature, 1) + ",";
    json += "\"currentHum\": " + String(humidity, 1) + ",";
    json += "\"maxTemp\": " + String(maxTemp, 1) + ",";
    json += "\"minTemp\": " + String(minTemp, 1) + ",";
    json += "\"sysTime\": \"" + getClockTime() + "\",";
    
    // 1. Live history data (generated on the fly)
    json += "\"live\": {";
    json += "\"times\": [";
    for(int i=0; i<liveCounter; i++) {
      char buf[10];
      sprintf(buf, "\"%02d:%02d:%02d\"", liveTimeHour[i], liveTimeMin[i], liveTimeSec[i]);
      json += String(buf);
      if(i < liveCounter - 1) json += ",";
    }
    json += "],\"temps\": [";
    for(int i=0; i<liveCounter; i++) {
      json += String(tempLiveHistory[i], 1); if(i < liveCounter - 1) json += ",";
    }
    json += "],\"hums\": [";
    for(int i=0; i<liveCounter; i++) {
      json += String(humLiveHistory[i], 1); if(i < liveCounter - 1) json += ",";
    }
    json += "]},";

    // 2. 24-hour average data (generated on the fly)
    json += "\"history24h\": {";
    json += "\"times\": [";
    for(int i=0; i<history24hCounter; i++) {
      char buf[8];
      sprintf(buf, "\"%02d:%02d\"", history24hHour[i], history24hMin[i]);
      json += String(buf);
      if(i < history24hCounter - 1) json += ",";
    }
    json += "],\"temps\": [";
    for(int i=0; i<history24hCounter; i++) {
      json += String(temp24hHistory[i], 1); if(i < history24hCounter - 1) json += ",";
    }
    json += "],\"hums\": [";
    for(int i=0; i<history24hCounter; i++) {
      json += String(hum24hHistory[i], 1); if(i < history24hCounter - 1) json += ",";
    }
    json += "]}";
  }
  json += "}";
  server.send(200, "application/json", json);
}

// Reset endpoint
void handleReset() {
  resetAllData();
  server.send(200, "text/plain", "OK");
}

void setup() {
  Serial.begin(115200);
  dht.begin();

  // Disable Wi-Fi sleep for more reliable response times
  WiFi.setSleep(false);

  // Connect to Wi-Fi
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  
  int connectionTries = 0;
  while (WiFi.status() != WL_CONNECTED && connectionTries < 40) {
    delay(500);
    Serial.print(".");
    connectionTries++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi connected!");
    Serial.print("IP address: "); Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWi-Fi failed on startup. Continuing anyway; reconnect logic will handle it...");
  }

  // Initialize and sync clock over NTP
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  Serial.println("Syncing clock via NTP...");

  // Web server routes
  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/reset", handleReset);
  
  server.begin();
  Serial.println("Web server is active!");
  
  lastMinuteMillis = millis();
}

void loop() {
  // --- WI-FI SAFETY: Auto-reconnect ---
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nWi-Fi lost! Attempting to reconnect...");
    WiFi.disconnect();
    WiFi.begin(ssid, password);
    
    int reconnectTries = 0;
    while (WiFi.status() != WL_CONNECTED && reconnectTries < 20) {
      delay(500);
      Serial.print(".");
      reconnectTries++;
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\nReconnected!");
      Serial.print("IP address: "); Serial.println(WiFi.localIP());
    }
  }

  server.handleClient();

  unsigned long currentMillis = millis();
  
  // 1. READ SENSOR AND LOG LIVE HISTORY (Every 3 seconds)
  if (currentMillis - previousMillis >= interval) {
    previousMillis = currentMillis;

    humidity = dht.readHumidity() - 0.0;
    temperature = dht.readTemperature() - 1.7;
    
    if (!isnan(humidity) && !isnan(temperature)) {
      addToLiveHistory(temperature, humidity);
      
      // Accumulate for per-minute average
      tempMinutSumma += temperature;
      humMinutSumma += humidity;
      minutMätningarAntal++;
      
      Serial.print("Live -> Temp: "); Serial.print(temperature);
      Serial.print(" C | Humidity: "); Serial.print(humidity); Serial.println(" %");
    }
  }

  // 2. CALCULATE AVERAGE AND SAVE TO 24H CHART (Every minute / 60000 ms)
  if (currentMillis - lastMinuteMillis >= 60000) {
    lastMinuteMillis = currentMillis;
    
    if (minutMätningarAntal > 0) {
      float medelTempMinut = tempMinutSumma / minutMätningarAntal;
      float medelHumMinut = humMinutSumma / minutMätningarAntal;
      
      // Store in 24-hour buffer
      addTo24hHistory(medelTempMinut, medelHumMinut);
      Serial.print("=== [MINUTE AVG SAVED] Time: "); Serial.print(getClockTimeShort());
      Serial.print(" | Temp: "); Serial.print(medelTempMinut);
      Serial.print(" C | Humidity: "); Serial.print(medelHumMinut); Serial.println(" % ===");
      
      // Reset per-minute accumulators for the next minute
      tempMinutSumma = 0.0;
      humMinutSumma = 0.0;
      minutMätningarAntal = 0;
    }
  }
}
