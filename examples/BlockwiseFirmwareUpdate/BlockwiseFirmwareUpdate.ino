// PulseCoAP — BlockwiseFirmwareUpdate
//
// Downloads a firmware image from a CoAP server with Block2 (RFC 7959) and
// writes each block to the ESP32's OTA partition as it arrives, using
// Client::getBlockwise(). The image is never held in RAM, so it can be far
// larger than PULSECOAP_BLOCK2_MAX_BODY.
//
// The server can be any RFC 7959 server that serves the .bin at kPath, for
// example libcoap's coap-server, Californium, or a PulseCoAP server.
//
// Configuration: these #defines must reach the library's own source files
// too. In PlatformIO put them in build_flags (-DPULSECOAP_ENABLE_BLOCKWISE=1
// and so on); in the Arduino IDE, set them in PulseCoAPConfig.h.

#define PULSECOAP_ENABLE_BLOCKWISE 1
#define PULSECOAP_BLOCK_SZX        4    // 256-byte blocks
#define PULSECOAP_MAX_MSG_SIZE     320  // one block + headers and options
#define PULSECOAP_BLOCK2_MAX_BODY  16   // get() reassembly buffer; unused here

#include <WiFi.h>
#include <WiFiUdp.h>
#include <Update.h>
#include <PulseCoAP.h>
#include <PulseCoAPTransportArduinoUDP.h>

const char* kSsid     = "YOUR_WIFI_SSID";
const char* kPassword = "YOUR_WIFI_PASSWORD";
const char* kPath     = "/firmware.bin";

WiFiUDP                        udp;
pulsecoap::ArduinoUdpTransport transport(udp);
pulsecoap::TransactionPool     transactions;
pulsecoap::Client              client(transport, transactions);

pulsecoap::Endpoint server;

// Called once per block, in order. Return false to stop the download.
bool onFirmwareBlock(const pulsecoap::ClientBlock& block, void* /*ctx*/) {
    if (block.num == 0 && !Update.begin(UPDATE_SIZE_UNKNOWN)) {
        Serial.printf("Update.begin failed: %s\n", Update.errorString());
        return false;
    }
    size_t written = Update.write(const_cast<uint8_t*>(block.data), block.length);
    if (written != block.length) {
        Serial.printf("Flash write failed at offset %lu: %s\n",
                      (unsigned long)block.offset, Update.errorString());
        Update.abort();
        return false;
    }
    Serial.printf("Block %lu: %u bytes at offset %lu%s\n",
                  (unsigned long)block.num, (unsigned)block.length,
                  (unsigned long)block.offset, block.more ? "" : " (last)");
    return true;
}

// Called once when the download ends (not after onFirmwareBlock returns false).
void onFirmwareDone(const pulsecoap::ClientResponse& res, void* /*ctx*/) {
    uint8_t code = static_cast<uint8_t>(res.code);
    if (pulsecoap::codeClass(code) != 2) {
        Serial.printf("Server answered %u.%02u, no update\n",
                      pulsecoap::codeClass(code), pulsecoap::codeDetail(code));
        return;
    }
    Serial.printf("Downloaded %u bytes\n", (unsigned)res.payloadLength);
    if (Update.end(true)) {
        Serial.println("Update complete, restarting");
        delay(500);
        ESP.restart();
    } else {
        Serial.printf("Update.end failed: %s\n", Update.errorString());
    }
}

void onTimeout(void* /*ctx*/) {
    Serial.println("Download timed out");
    if (Update.isRunning()) Update.abort();
}

void setup() {
    Serial.begin(115200);
    WiFi.begin(kSsid, kPassword);
    while (WiFi.status() != WL_CONNECTED) { delay(250); Serial.print("."); }
    Serial.printf("\nIP: %s\n", WiFi.localIP().toString().c_str());

    // The CoAP server's address.
    server.ip[0] = 192; server.ip[1] = 168; server.ip[2] = 1; server.ip[3] = 42;
    server.port  = 5683;

    client.begin();
    client.setTimeoutHandler(onTimeout);
    if (!client.getBlockwise(server, kPath, onFirmwareBlock, onFirmwareDone)) {
        Serial.println("Could not start the download");
    }
}

void loop() {
    client.poll(millis());
}
