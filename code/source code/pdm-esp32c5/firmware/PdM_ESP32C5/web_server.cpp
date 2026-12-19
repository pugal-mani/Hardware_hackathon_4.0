#include "web_server.h"
#include "app_state.h"
#include "history.h"
#include "dashboard_html.h"
#include <WiFi.h>
#include <WebServer.h>
#include <math.h>

static WebServer server(80);

// ---- tiny JSON writer into a fixed buffer ---------------------------------
class Json {
 public:
  Json(char* buf, size_t cap) : b(buf), cap(cap) { b[0] = 0; }
  void raw(const char* s) { while (*s && n < cap - 1) b[n++] = *s++; b[n] = 0; }
  void key(const char* k) { sep(); raw("\""); raw(k); raw("\":"); first = true; }
  void num(const char* k, float v, int dp = 2) { key(k); val(v, dp); first = false; }
  void str(const char* k, const char* v) { key(k); raw("\""); raw(v); raw("\""); first = false; }
  void boolean(const char* k, bool v) { key(k); raw(v ? "true" : "false"); first = false; }
  void val(float v, int dp) {
    if (isnan(v) || isinf(v)) { raw("null"); return; }
    char t[24];
    snprintf(t, sizeof t, "%.*f", dp, v);
    raw(t);
  }
  void open(char c)  { sep(); char s[2] = {c, 0}; raw(s); first = true; }
  void close(char c) { char s[2] = {c, 0}; raw(s); first = false; }
  void item(float v, int dp) { sep(); val(v, dp); first = false; }
  void itemStr(const char* v) { sep(); raw("\""); raw(v); raw("\""); first = false; }
  void sep() { if (!first) raw(","); first = true; }
  size_t len() const { return n; }
 private:
  char* b; size_t cap; size_t n = 0; bool first = true;
};

static void addHints(Json& j, uint32_t h) {
  j.key("hints"); j.open('[');
  if (h & HINT_ISO_ZONE_D)   j.itemStr("ISO 10816 zone D: vibration can cause damage");
  if (h & HINT_ISO_ZONE_C)   j.itemStr("ISO 10816 zone C: plan maintenance");
  if (h & HINT_UNBALANCE)    j.itemStr("1x dominant: unbalance suspected");
  if (h & HINT_MISALIGNMENT) j.itemStr("High 2x: misalignment suspected");
  if (h & HINT_LOOSENESS)    j.itemStr("1x/2x/3x harmonics: mechanical looseness suspected");
  if (h & HINT_IMPACTING)    j.itemStr("High kurtosis/crest: impacts, bearing defect or rubbing");
  if (h & HINT_OVERTEMP)     j.itemStr("Temperature above warning limit");
  if (h & HINT_TREND_UP)     j.itemStr("Vibration trending up towards zone D");
  if (h & HINT_NO_TEMP)      j.itemStr("DS18B20 not detected");
  if (h & HINT_NO_RPM)       j.itemStr("No speed signal: 1x/2x/3x diagnosis disabled");
  j.close(']');
}

static void handleLive() {
  static char buf[9000];
  Json j(buf, sizeof buf);
  const HealthOut& h = g.health;
  const VibResult& v = g.vib;
  j.open('{');
  j.num("up", millis() / 1000.0f, 0);
  j.num("seq", g.vibValid ? v.seq : 0, 0);
  j.str("status", statusName(h.status));
  j.num("health", h.health, 1);
  j.boolean("running", h.running);
  j.boolean("learning", h.learning);
  j.num("learn_pct", h.learnPct, 0);
  char zone[2] = {h.isoZone ? h.isoZone : '-', 0};
  j.str("zone", zone);
  j.num("vel", v.vel_mms, 2);
  j.num("acc", v.acc_rms_g * 1000.0f, 1);    // mg
  j.num("peak", v.peak_g * 1000.0f, 1);      // mg
  j.num("crest", v.crest, 2);
  j.num("kurt", v.kurt, 2);
  j.num("dom", v.dom_hz, 1);
  j.num("dom_amp", v.dom_amp_g * 1000.0f, 2);
  j.num("a1x", v.amp1x_g * 1000.0f, 2);
  j.num("a2x", v.amp2x_g * 1000.0f, 2);
  j.num("a3x", v.amp3x_g * 1000.0f, 2);
  j.str("axis", v.worst == 0 ? "X" : v.worst == 1 ? "Y" : "Z");
  j.num("rpm", g.rpm, 0);
  j.num("temp", g.tempC, 1);
  j.num("mpu_temp", g.mpuDieC, 1);
  j.num("vbat", g.vbat, 2);
  j.num("anom", h.anomaly, 2);
  j.key("z"); j.open('{');
  for (int i = 0; i < NFEAT; i++) j.num(FEAT_NAMES[i], h.z[i], 2);
  j.close('}');
  j.key("axes"); j.open('[');
  for (int a = 0; a < 3; a++) {
    j.open('{');
    j.num("vel", v.ax[a].vel_mms, 2);
    j.num("rms", v.ax[a].rms_g * 1000.0f, 1);
    j.num("kurt", v.ax[a].kurt, 2);
    j.close('}');
  }
  j.close(']');
  j.num("slope", g.trendSlope, 3);
  j.num("eta_h", g.etaHours, 1);
  addHints(j, h.hints);
  j.boolean("relay", g.relayOut);
  j.boolean("manual", g.relayManual);
  j.boolean("latched", g.tripLatched);
  j.boolean("autotrip", g.autoTrip);
  j.boolean("mpu_ok", g.mpuOk);
  j.boolean("ap", g.apMode);
  j.num("rssi", g.apMode ? NAN : (float)WiFi.RSSI(), 0);
  j.str("ip", g.ip.c_str());
  j.num("ovf", g.fifoOverflows, 0);
  j.key("iso"); j.open('[');
  j.item(ISO_AB, 2); j.item(ISO_BC, 2); j.item(ISO_CD, 2);
  j.close(']');
  j.num("df", v.df_hz, 4);
  j.key("spec"); j.open('[');
  for (int i = 0; i < SPECTRUM_BINS; i++) j.item(g.vibValid ? v.spectrum[i] * 1000.0f : 0, 2);  // mg
  j.close(']');
  j.close('}');
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", buf);
}

static void handleHistory() {
  // Stream as chunks so ~1000 points do not need one big buffer
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", "");
  char chunk[1100];
  size_t n = historyCount();
  snprintf(chunk, sizeof chunk, "{\"period\":%d,\"n\":%u", HISTORY_PERIOD_S, (unsigned)n);
  server.sendContent(chunk);

  const char* names[4] = {"vel", "temp", "rpm", "health"};
  for (int f = 0; f < 4; f++) {
    size_t len = snprintf(chunk, sizeof chunk, ",\"%s\":[", names[f]);
    for (size_t i = 0; i < n; i++) {
      const HistPoint& p = historyAt(i);
      char t[16];
      switch (f) {
        case 0: snprintf(t, sizeof t, "%.2f", p.vel_cmms / 100.0f); break;
        case 1: if (p.temp_dC == INT16_MIN) strcpy(t, "null");
                else snprintf(t, sizeof t, "%.1f", p.temp_dC / 10.0f); break;
        case 2: snprintf(t, sizeof t, "%u", p.rpm); break;
        default: snprintf(t, sizeof t, "%u", p.health); break;
      }
      if (i) chunk[len++] = ',';
      size_t tl = strlen(t);
      memcpy(chunk + len, t, tl);
      len += tl;
      if (len > sizeof chunk - 24) { chunk[len] = 0; server.sendContent(chunk); len = 0; }
    }
    chunk[len++] = ']';
    chunk[len] = 0;
    server.sendContent(chunk);
  }
  server.sendContent("}");
  server.sendContent("");   // end chunked transfer
}

static void handleCsv() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Content-Disposition", "attachment; filename=pdm_history.csv");
  server.send(200, "text/csv", "");
  server.sendContent("age_s,vel_mms,temp_c,rpm,health,status\n");
  size_t n = historyCount();
  char line[80];
  for (size_t i = 0; i < n; i++) {
    const HistPoint& p = historyAt(i);
    long age = (long)(n - 1 - i) * HISTORY_PERIOD_S;
    char temp[12];
    if (p.temp_dC == INT16_MIN) strcpy(temp, "");
    else snprintf(temp, sizeof temp, "%.1f", p.temp_dC / 10.0f);
    snprintf(line, sizeof line, "-%ld,%.2f,%s,%u,%u,%s\n", age, p.vel_cmms / 100.0f, temp,
             p.rpm, p.health, statusName((MachineStatus)p.status));
    server.sendContent(line);
  }
  server.sendContent("");
}

static bool argOn() { return server.hasArg("on") && server.arg("on").toInt() != 0; }
static void ok() { server.send(200, "application/json", "{\"ok\":true}"); }

void webBegin() {
  server.on("/", HTTP_GET, [] {
    server.send_P(200, "text/html", DASHBOARD_HTML);
  });
  server.on("/api/live", HTTP_GET, handleLive);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/csv", HTTP_GET, handleCsv);
  server.on("/api/relay", HTTP_POST, [] { appSetRelay(argOn()); ok(); });
  server.on("/api/ack", HTTP_POST, [] { appAckTrip(); ok(); });
  server.on("/api/autotrip", HTTP_POST, [] { appSetAutoTrip(argOn()); ok(); });
  server.on("/api/baseline/reset", HTTP_POST, [] { appResetBaseline(); ok(); });
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();
}

void webLoop() { server.handleClient(); }
