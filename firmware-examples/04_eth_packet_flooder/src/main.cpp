#include <Arduino.h>
#include <ETH.h>
#include <WiFi.h>
#include "lwip/netif.h"
#include "lwip/pbuf.h"

// ---- Flood mode selection ----
// Override at build time: pio run -- -e esp32dev -D FLOOD_MODE=FLOOD_ARP
#define FLOOD_UDP 0
#define FLOOD_ARP 1
#ifndef FLOOD_MODE
#define FLOOD_MODE FLOOD_UDP
#endif

// ---- UDP flood target configuration ----
static const uint8_t  DST_MAC[6]  = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static const uint8_t  DST_IP[4]   = {224, 0, 0, 251};
static const uint16_t DST_PORT    = 5353;
static const uint16_t SRC_PORT    = 5353;
static const size_t   PAYLOAD_LEN = 1024;  // max UDP payload at 1500-byte MTU

bool eth_connected = false;

void onEvent(arduino_event_id_t event, arduino_event_info_t info) {
    switch (event) {
        case ARDUINO_EVENT_ETH_START:      Serial.println("ETH Started");    break;
        case ARDUINO_EVENT_ETH_CONNECTED:  Serial.println("ETH Link UP");
                                           eth_connected = true;             break;
        case ARDUINO_EVENT_ETH_DISCONNECTED: Serial.println("ETH Link DOWN");
                                           eth_connected = false;            break;
        default: break;
    }
}

static uint16_t ip_checksum(const uint8_t* data, size_t len) {
    uint32_t sum = 0;
    for (size_t i = 0; i + 1 < len; i += 2)
        sum += ((uint16_t)data[i] << 8) | data[i + 1];
    if (len & 1)
        sum += (uint16_t)data[len - 1] << 8;
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return ~(uint16_t)sum;
}

void sendUDPFrame() {
    if (!eth_connected) return;

    static uint16_t ip_id = 0;

    size_t udp_len   = 8 + PAYLOAD_LEN;
    size_t ip_len    = 20 + udp_len;
    const size_t frame_len = 14 + ip_len;

    struct pbuf* p = pbuf_alloc(PBUF_RAW, frame_len, PBUF_RAM);
    if (!p) { Serial.println("pbuf alloc failed"); return; }

    uint8_t* b = (uint8_t*)p->payload;
    memset(b, 0, frame_len);

    uint8_t src_mac[6];
    ETH.macAddress(src_mac);
    IPAddress src_ip = ETH.localIP();

    // Ethernet header
    memcpy(b,     DST_MAC, 6);
    memcpy(b + 6, src_mac, 6);
    b[12] = 0x08; b[13] = 0x00;  // EtherType IPv4

    // 10% chance IP-len is malformed
    if (random(0, 10)){
        ip_len = (uint8_t)random(0, 256);
    }

    // IP header
    uint8_t* ip = b + 14;
    ip[0]  = 0x45;                          // version=4, IHL=5
    ip[2]  = (ip_len >> 8) & 0xFF;
    ip[3]  = ip_len & 0xFF;
    ip[4]  = (ip_id >> 8) & 0xFF;
    ip[5]  = ip_id++ & 0xFF;
    ip[6]  = 0x40;                          // Don't Fragment
    ip[8]  = 64;                            // TTL
    ip[9]  = 0x11;                          // protocol: UDP
    ip[12] = src_ip[0]; ip[13] = src_ip[1]; ip[14] = src_ip[2]; ip[15] = src_ip[3];
    ip[16] = DST_IP[0]; ip[17] = DST_IP[1]; ip[18] = DST_IP[2]; ip[19] = DST_IP[3];
    uint16_t csum = ip_checksum(ip, 20);
    ip[10] = (csum >> 8) & 0xFF;
    ip[11] = csum & 0xFF;

    // UDP header
    uint8_t* udp = b + 34;
    udp[0] = (SRC_PORT >> 8) & 0xFF;
    udp[1] = SRC_PORT & 0xFF;
    udp[2] = (DST_PORT >> 8) & 0xFF;
    udp[3] = DST_PORT & 0xFF;
    udp[4] = (udp_len >> 8) & 0xFF;
    udp[5] = udp_len & 0xFF;
    // udp[6..7] = 0x0000: checksum disabled (valid for IPv4)

    // 10% chance UDP-len is malformed
    if (random(0, 10)){
        udp[4] = (uint8_t)random(0, 256);
        udp[5] = (uint8_t)random(0, 256);
    }

    // Random payload
    for (size_t i = 8; i < udp_len; i++)
        udp[i] = (uint8_t)random(0, 256);

    struct netif* lwip_netif = netif_get_by_index(2);
    if (lwip_netif) {
        err_t err = lwip_netif->linkoutput(lwip_netif, p);
        if (err != ERR_OK) {
            Serial.printf("linkoutput error: %d\n", err);
            ESP.restart();
        }
    }

    pbuf_free(p);
}

void sendARPFrame() {
    if (!eth_connected) return;

    const size_t frame_len = 14 + 28;  // Ethernet + ARP

    struct pbuf* p = pbuf_alloc(PBUF_RAW, frame_len, PBUF_RAM);
    if (!p) { Serial.println("pbuf alloc failed"); return; }

    uint8_t* b = (uint8_t*)p->payload;
    memset(b, 0, frame_len);

    uint8_t src_mac[6];
    ETH.macAddress(src_mac);

    // Ethernet header
    memset(b, 0xFF, 6);              // dst: broadcast
    memcpy(b + 6, src_mac, 6);
    b[12] = 0x08; b[13] = 0x06;     // EtherType ARP

    // ARP payload
    uint8_t* arp = b + 14;
    arp[0] = 0x00; arp[1] = 0x01;   // HTYPE: Ethernet
    arp[2] = 0x08; arp[3] = 0x00;   // PTYPE: IPv4
    arp[4] = 6;                      // HLEN
    arp[5] = 4;                      // PLEN
    arp[6] = 0x00; arp[7] = 0x01;   // OPER: request

    memcpy(arp + 8, src_mac, 6);     // SHA: our MAC
    // SPA = TPA: same random IP — gratuitous ARP / announcement
    arp[14] = arp[24] = (uint8_t)random(1, 255);
    arp[15] = arp[25] = (uint8_t)random(0, 256);
    arp[16] = arp[26] = (uint8_t)random(0, 256);
    arp[17] = arp[27] = (uint8_t)random(1, 255);
    // THA: zeros

    struct netif* lwip_netif = netif_get_by_index(2);
    if (lwip_netif) {
        err_t err = lwip_netif->linkoutput(lwip_netif, p);
        if (err != ERR_OK) {
            Serial.printf("linkoutput error: %d\n", err);
            ESP.restart();
        }
    }

    pbuf_free(p);
}

void setup() {
    Serial.begin(2000000);
    delay(1000);
    WiFi.onEvent(onEvent);
    Serial.println("Initializing RTL8201F Ethernet...");
    if (!ETH.begin()) {
        Serial.println("ETH init failed!");
        while (1) delay(1000);
    }
}

void loop() {
    if (eth_connected) {
#if FLOOD_MODE == FLOOD_ARP
        sendARPFrame();
#else
        sendUDPFrame();
#endif
    }
}
