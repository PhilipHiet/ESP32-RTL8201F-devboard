#include <Arduino.h>
#include <ETH.h>
#include <WiFi.h>

// Include necessary LwIP and ESP-IDF networking headers
#include "lwip/netif.h"
#include "lwip/pbuf.h"

bool eth_connected = false;

// Event listener to ensure we only transmit when the physical link is UP
void onEvent(arduino_event_id_t event, arduino_event_info_t info) {
    switch (event) {
        case ARDUINO_EVENT_ETH_START:
            Serial.println("ETH Started");
            break;
        case ARDUINO_EVENT_ETH_CONNECTED:
            Serial.println("ETH Link UP");
            eth_connected = true;
            break;
        case ARDUINO_EVENT_ETH_DISCONNECTED:
            Serial.println("ETH Link DOWN");
            eth_connected = false;
            break;
        default:
            break;
    }
}

void sendRawEthernetFrame() {
    if (!eth_connected) return;

    // Ethernet Frame parameters
    // Destination: Broadcast (FF:FF:FF:FF:FF:FF)
    uint8_t dest_mac[6] = {0x00, 0x15, 0x7e, 0x12, 0x34, 0x56};
    
    // Source: Our own ESP32 MAC address
    uint8_t src_mac[6];
    ETH.macAddress(src_mac);

    // EtherType: 0x88B5 IEEE for Local Experimental use
    
    uint16_t ether_type = 0x0806; 
    
    // Payload length: 46 bytes 
    // (14 byte header + 46 byte payload = 60 bytes minimum frame size before FCS hardware appending)
    size_t payload_len = 1496;      
    size_t frame_len = 14 + payload_len; 

    // 1. Allocate an LwIP raw packet buffer (pbuf)
    struct pbuf* p = pbuf_alloc(PBUF_RAW, frame_len, PBUF_RAM);
    if (p == NULL) {
        Serial.println("Failed to allocate pbuf");
        return;
    }

    uint8_t* buffer = (uint8_t*)p->payload;

    memcpy(buffer, "\000\025~\0224V\304\357\273a(\215\206\335`\006\353\233\005\260,@\375\000\002\a\000\000\000\000H\374\326H\333Si\336\375\000\002\a\000\000\000\000\002\025~\377\376\0224V:\000\000\001[\343\274\304\200\000\025L6*\032\265\321\310\374i\000\000\000\000\033\315\003\000\000\000\000\000\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037 !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\177\200\201\202\203\204\205\206\207\210\211\212\213\214\215\216\217\220\221\222\223\224\225\226\227\230\231\232\233\234\235\236\237\240\241\242\243\244\245\246\247\250\251\252\253\254\255\256\257\260\261\262\263\264\265\266\267\270\271\272\273\274\275\276\277\300\301\302\303\304\305\306\307\310\311\312\313\314\315\316\317\320\321\322\323\324\325\326\327\330\331\332\333\334\335\336\337\340\341\342\343\344\345\346\347\350\351\352\353\354\355\356\357\360\361\362\363\364\365\366\367\370\371\372\373\374\375\376\377\000\001\002\003\004\005\006\a\b\t\n\v\f\r\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037 !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\177\200\201\202\203\204\205\206\207\210\211\212\213\214\215\216\217\220\221\222\223\224\225\226\227\230\231\232\233\234\235\236\237\240\241\242\243\244\245\246\247\250\251\252\253\254\255\256\257\260\261\262\263\264\265\266\267\270\271\272\273\274\275\276\277\300\301\302\303\304\305\306\307\310\311\312\313\314\315\316\317\320\321\322\323\324\325\326\327\330\331\332\333\334\335\336\337\340\341\342\343\344\345\346\347\350\351\352\353\354\355\356\357\360\361\362\363\364\365\366\367\370\371\372\373\374\375\376\377\000\001\002\003\004\005\006\a\b\t\n\v\f\r\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037 !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\177\200\201\202\203\204\205\206\207\210\211\212\213\214\215\216\217\220\221\222\223\224\225\226\227\230\231\232\233\234\235\236\237\240\241\242\243\244\245\246\247\250\251\252\253\254\255\256\257\260\261\262\263\264\265\266\267\270\271\272\273\274\275\276\277\300\301\302\303\304\305\306\307\310\311\312\313\314\315\316\317\320\321\322\323\324\325\326\327\330\331\332\333\334\335\336\337\340\341\342\343\344\345\346\347\350\351\352\353\354\355\356\357\360\361\362\363\364\365\366\367\370\371\372\373\374\375\376\377\000\001\002\003\004\005\006\a\b\t\n\v\f\r\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037 !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\177\200\201\202\203\204\205\206\207\210\211\212\213\214\215\216\217\220\221\222\223\224\225\226\227\230\231\232\233\234\235\236\237\240\241\242\243\244\245\246\247\250\251\252\253\254\255\256\257\260\261\262\263\264\265\266\267\270\271\272\273\274\275\276\277\300\301\302\303\304\305\306\307\310\311\312\313\314\315\316\317\320\321\322\323\324\325\326\327\330\331\332\333\334\335\336\337\340\341\342\343\344\345\346\347\350\351\352\353\354\355\356\357\360\361\362\363\364\365\366\367\370\371\372\373\374\375\376\377\000\001\002\003\004\005\006\a\b\t\n\v\f\r\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037 !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\177\200\201\202\203\204\205\206\207\210\211\212\213\214\215\216\217\220\221\222\223\224\225\226\227\230\231\232\233\234\235\236\237\240\241\242\243\244\245\246\247\250\251\252\253\254\255\256\257\260\261\262\263\264\265\266\267\270\271\272\273\274\275\276\277\300\301\302\303\304\305\306\307\310\311\312\313\314\315\316\317\320\321\322\323\324\325\326\327\330\331\332\333\334\335\336\337\340\341\342\343\344\345\346\347\350\351\352\353\354\355\356\357\360\361\362\363\364\365\366\367\370\371\372\373\374\375\376\377\000\001\002\003\004\005\006\a\b\t\n\v\f\r\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037 !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~\177\200\201\202\203\204\205\206\207\210\211\212\213\214\215\216\217\220\221\222\223\224\225\226\227\230\231\232\233\234\235\236\237", 1510);
    // 2. Build the Ethernet Header (14 bytes)
    memcpy(buffer, dest_mac, 6);        // Bytes 0-5: Destination MAC
    memcpy(buffer + 6, src_mac, 6);     // Bytes 6-11: Source MAC
    
    buffer[12] = (ether_type >> 8) & 0xFF; // Byte 12: EtherType High Byte
    buffer[13] = ether_type & 0xFF;        // Byte 13: EtherType Low Byte
    //memcpy(buffer+14, "`\000\000\000\000\210:\377\376\200\000\000\000\000\000\000Bb1\377\376\v\273\277\377\002\000\000\000\000\000\000\000\000\000\000\000\000\000\001\206\000\237\262@\330\000<\000\000\000\000\000\000\000\000\003\004@\340\000\001Q\200\000\0008@\000\000\000\000\375\000\002\b\000\000\000\000\000\000\000\000\000\000\000\000\030\003\000\030\000\000\000<\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\031\003\000\000\000\000\000\024\375\000\002\b\000\000\000\000\000\000\000\000\000\000\000\001\037\003\000\000\000\000\000\024\vlocaldomain\000\000\000\000\005\001\000\000\000\000\005\334\001\001@b1\v\273\277", 177);
    // memcpy(buffer+14, "E\000\000\255F\026@\000\377\021V\204\300\250=\001\340\000\000\373\024\351\024\351\000\231\323\301", 28);

    // 3. Fill the payload with random bytes
    for (int i = 12; i < frame_len; i++) {
        buffer[i] = (uint8_t)random(0, 256);
    }

    // 4. Get the underlying LwIP network interface ("en0" = first Ethernet in LwIP)
    struct netif* lwip_netif = netif_get_by_index(2);
    if (lwip_netif != NULL) {
        // 5. Inject the frame directly into the Data Link Layer!
        err_t err = lwip_netif->linkoutput(lwip_netif, p);

        if (err == ERR_OK) {
            Serial.println("Raw Layer 2 frame sent successfully!");
        } else {
            Serial.printf("Failed to send frame, LwIP err: %d\n", err);
            ESP.restart();
        }
    }

    // 6. Free the buffer to prevent memory leaks
    pbuf_free(p);
}

void setup() {
    Serial.begin(2000000);
    delay(1000);

    // Register network event callback
    WiFi.onEvent(onEvent); // Note: Use WiFi.onEvent(onEvent) if on older Arduino Core 2.x

    Serial.println("Initializing RTL8201F Ethernet...");
    
    // Initialize Ethernet hardware
    if (!ETH.begin()) {
        Serial.println("Ethernet initialization failed!");
        while(1) { delay(1000); }
    }
}

void loop() {
    if (eth_connected) {
        sendRawEthernetFrame();
    }
}