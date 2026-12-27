// ArduinoOTA for development uploads (`pio run -t upload --upload-port <host>`). The
// release path is POST /api/ota in api_server.
#pragma once

namespace ota {

// Starts ArduinoOTA once the bridge has an address. Its own mDNS is off: mdns.cpp owns mDNS.
// `on_start` runs when an upload is accepted, after any password check. loop() then blocks until the
// upload fails, or reboots the board when it succeeds.
void begin(const char* hostname, const char* password, void (*on_start)());
void loop();

}  // namespace ota
