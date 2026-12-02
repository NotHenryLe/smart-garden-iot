#include "web_ui.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <WebServer.h>

#include "commands.h"
#include "net.h"
#include "state.h"
#include "web_page.h"

namespace {

WebServer server(80);
bool mdns_started = false;

void send_json(int code, const JsonDocument& doc) {
    String body;
    serializeJson(doc, body);
    server.send(code, "application/json", body);
}

void handle_state() {
    char a_buf[512], b_buf[384];
    JsonDocument doc;
    if (gm::build_node_a_telemetry(g.a, 0, a_buf, sizeof a_buf) > 0) doc["node_a"] = serialized(a_buf);
    if (g.nodeb_seen && gm::build_node_b_telemetry(g.b, 0, b_buf, sizeof b_buf) > 0) {
        doc["node_b"] = serialized(b_buf);
        doc["node_b_age_s"] = nodeb_age_ms(millis()) / 1000;
    } else {
        doc["node_b"] = nullptr;
    }
    JsonObject t = doc["thresholds"].to<JsonObject>();
    t["soil_dry"] = g.thr.soil_dry;
    t["fan_on_c"] = g.thr.fan_on_c;
    t["fan_full_c"] = g.thr.fan_full_c;
    t["light_low"] = g.thr.light_low;
    t["light_from_h"] = g.thr.light_from_h;
    t["light_to_h"] = g.thr.light_to_h;
    t["tank_block"] = g.thr.tank_block;
    t["pump_max_s"] = g.thr.pump_max_s;
    doc["fw"] = FW_VERSION;
    doc["uptime_s"] = millis() / 1000;
    doc["gateway_online"] = net_online();
    char sim[112];
    gs::apply_text(g.sim, "sim", sim, sizeof sim);  // status only, changes nothing
    doc["sim"] = sim;
    send_json(200, doc);
}

// Body: one "sim ..." text command, as on the serial monitor.
void handle_sim() {
    char reply[112];
    const bool ok = sim_command(server.arg("plain").c_str(), reply, sizeof reply);
    JsonDocument out;
    out["ok"] = ok;
    out["reply"] = reply;
    send_json(ok ? 200 : 400, out);
}

void handle_cmd() {
    const String& body = server.arg("plain");
    gm::Command cmd{};
    JsonDocument out;
    const gm::ParseError err = gm::parse_command(body.c_str(), body.length(), cmd, false);
    if (err != gm::ParseError::OK) {
        out["ok"] = false;
        out["error"] = gm::parse_error_name(err);
        send_json(400, out);
        return;
    }
    const CmdResult r = handle_command(cmd, CmdSource::WEB);
    if (r.pending) {
        out["pending"] = true;
        send_json(202, out);
    } else if (r.ok) {
        out["ok"] = true;
        send_json(200, out);
    } else {
        out["ok"] = false;
        out["error"] = r.error;
        send_json(409, out);
    }
}

}  // namespace

void web_begin() {
    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", INDEX_HTML); });
    server.on("/api/state", HTTP_GET, handle_state);
    server.on("/api/cmd", HTTP_POST, handle_cmd);
    server.on("/api/sim", HTTP_POST, handle_sim);
    server.onNotFound([] { server.send(404, "text/plain", "not found"); });
    server.begin();
}

void web_poll() {
    if (!mdns_started && g.ip.length()) {
        mdns_started = MDNS.begin("smart-garden");
        if (mdns_started) MDNS.addService("http", "tcp", 80);
    }
    server.handleClient();
}
