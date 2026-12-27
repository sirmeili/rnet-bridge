// Setup/loop wiring only. The RNET engine, the network (Ethernet first, Wi-Fi fallback,
// portal), the HTTP/WebSocket API (docs/protocol.md), mDNS, OTA, and a USB serial front end.
// The bring-up console is the separate `esp32-console` env.
#include <Arduino.h>
#include <freertos/semphr.h>

#include <cstdio>

#include "config.h"
#include "double_reset.h"
#include "net/api_server.h"
#include "net/mdns.h"
#include "net/network.h"
#include "net/ota.h"
#include "net/settings.h"
#include "platform/log.h"
#include "platform/serial_port.h"
#include "platform/status_light_driver.h"
#include "rnet_engine.h"
#include "status_light.h"
#include "usb_cli.h"
#include "zone_model.h"

Log g_log(Serial);

namespace {

constexpr uint32_t kRestartDelayMs = 1000;  // lets the HTTP response or portal page go out first

rnet::EngineConfig engine_config() {
  rnet::EngineConfig c;
  c.inter_byte_timeout_ms = config::kRnetInterByteTimeoutMs;
  c.send_data_ack = config::kSendDataAck;
  c.data_handshake_type = config::kDataHandshakeType;
  c.session_start = config::kSessionStartEvent;
  return c;
}

SemaphoreHandle_t g_lock = nullptr;  // engine + model state, shared with the status page
Settings g_settings;
SerialPort g_port(Serial1);
rnet::ZoneModel g_model;
rnet::Engine g_engine(g_port, g_model, engine_config());
Network g_network(g_settings);
ApiServer* g_api = nullptr;
bridge::DoubleResetDetector g_double_reset;
bridge::StatusLight g_status_light;
UsbCli g_cli(Serial, Serial, g_engine, g_model, g_status_light, ApiServer::kCliIdBit);
StatusLightDriver g_status_light_driver;
bool g_restart_pending = false;
uint32_t g_restart_at_ms = 0;

bridge::StatusSnapshot status_snapshot() {
  bridge::StatusSnapshot s{};
  s.network = g_network.serving() != bridge::Iface::kNone;
  s.rnet_link = g_engine.link_up();
  s.client = g_api->has_client();
  s.portal = g_network.portal_active();
  s.restarting = g_restart_pending;
  s.uploading = g_api->ota_uploading();
  s.upload_progress = g_api->ota_progress();
  return s;
}

// For work that is about to block the main loop: there is no next tick to show it.
void show_light_now(const bridge::StatusSnapshot& s) {
  const uint32_t now = millis();
  g_status_light_driver.show_now(g_status_light.update(now, s), now);
}

// Shows purple for work that blocks the main loop and ends in a restart. If it fails instead, the
// loop's next tick shows the bridge's real state again.
void show_restarting_now() {
  bridge::StatusSnapshot s = status_snapshot();
  s.restarting = true;
  show_light_now(s);
}

void schedule_restart(uint32_t now_ms) {
  if (!g_restart_pending) {
    g_restart_pending = true;
    g_restart_at_ms = now_ms + kRestartDelayMs;
    show_restarting_now();
    LOG_WARN("restarting in %lu ms", static_cast<unsigned long>(kRestartDelayMs));
    // Tell WebSocket clients now, while there is time for the close frames to go out; otherwise
    // they only notice the reboot through their own timeouts (up to 75 s for Home Assistant).
    g_api->close_all();
  }
}

}  // namespace

void setup() {
  Serial.begin(config::kUsbSerialBaud);
  // First, with nothing up yet: the LED keeps its last colour through a reset, and starting the
  // network takes a while. It holds this colour until loop() runs.
  const uint32_t boot_ms = millis();
  g_status_light_driver.show_now(g_status_light.update(boot_ms, bridge::StatusSnapshot{}), boot_ms);
  Serial1.begin(config::kRnetBaud, SERIAL_8N1, config::kRnetRxPin, config::kRnetTxPin);
  g_cli.begin();

  const bool double_reset = g_double_reset.begin(Settings::double_reset_flag(), millis());
  Settings::set_double_reset_flag(true);
  if (double_reset) {
    LOG_WARN("double reset: opening the setup portal");
  }

  g_lock = xSemaphoreCreateMutex();
  char default_hostname[24];
  std::snprintf(default_hostname, sizeof(default_hostname), "rnet-bridge-%s", Network::id_suffix());
  g_settings.load(default_hostname);  // before the network: it sets the hostname
  g_api = new ApiServer(g_engine, g_model, g_network, g_settings, g_lock);  // once, at boot
  g_network.set_portal_hook([](bool opening) {
    if (opening) {
      // Opening the portal blocks for over half a second, so don't wait for the next tick.
      bridge::StatusSnapshot status = status_snapshot();
      status.portal = true;
      show_light_now(status);
    }
    g_api->set_paused(opening);
    // No mDNS while the portal is open: the API is paused, and saving Wi-Fi in the portal joins
    // Wi-Fi to test it, so the bridge was announced at its Wi-Fi address while serving on
    // Ethernet. Home Assistant then kept that address (docs/rnet-notes.md, M8 R6).
    if (opening) {
      mdns::stop();
    } else if (g_network.serving() != bridge::Iface::kNone) {
      mdns::announce(g_settings.hostname, Network::id(), config::kFirmwareVersion);
    }
  });
  g_network.set_portal_restart_hook(show_restarting_now);
  g_network.begin(double_reset);
  g_cli.set_status_hook([](Print& out) { g_network.print_status(out); });
  g_cli.set_scan_hook([](Print& out) { g_network.start_scan(out); });
  g_cli.set_aptest_hook([](Print& out, int channel) { g_network.start_test_ap(out, channel); });

  g_engine.set_frame_tap(&ApiServer::frame_tap, g_api);
  g_api->begin();
  LOG_INFO("RNET Bridge %s, proto %d, RNET on UART1 RX=GPIO%d TX=GPIO%d", config::kFirmwareVersion,
           bridge::kProtoVersion, config::kRnetRxPin, config::kRnetTxPin);
}

void loop() {
  const uint32_t now = millis();

  if (g_double_reset.should_clear(now)) {
    Settings::set_double_reset_flag(false);
  }

  g_network.loop(now);  // pauses/resumes the API around the portal (set_portal_hook)
  if (g_network.take_serving_changed() && g_network.serving() != bridge::Iface::kNone) {
    if (!g_network.portal_active()) {  // otherwise announced when the portal closes
      mdns::announce(g_settings.hostname, Network::id(), config::kFirmwareVersion);
    }
    ota::begin(g_settings.hostname, g_settings.ota_password, show_restarting_now);
  }
  ota::loop();

  xSemaphoreTake(g_lock, portMAX_DELAY);
  g_engine.tick(now);
  rnet::CommandResult r{};
  while (g_engine.next_result(r)) {
    if (ApiServer::owns_result(r.id)) {
      g_api->on_result(r);
    } else {
      g_cli.on_result(r);
    }
  }
  const uint8_t changed = g_model.take_changed();
  const bool link_changed = g_engine.take_link_changed();
  if (link_changed) {
    LOG_INFO("RNET link %s", g_engine.link_up() ? "up" : "down");
  }
  g_api->loop(now, changed, link_changed);
  g_cli.poll(now, changed, link_changed);
  xSemaphoreGive(g_lock);

  // Before the light: after a portal save, purple is already showing and must stay.
  if (g_api->take_restart_requested() || g_network.take_restart_requested()) {
    schedule_restart(now);
  }
  if (g_api->take_factory_reset_requested()) {
    schedule_restart(now);  // first, so purple shows while the erase blocks
    LOG_WARN("factory reset: erasing settings and Wi-Fi credentials");
    Settings::factory_reset();
  }

  // Not `now`: a hook may have updated the light since, and its clock can't go back.
  const uint32_t light_ms = millis();
  g_status_light_driver.show(g_status_light.update(light_ms, status_snapshot()), light_ms);

  if (g_restart_pending && static_cast<int32_t>(now - g_restart_at_ms) >= 0) {
    ESP.restart();
  }
}
