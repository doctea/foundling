// foundling serial output: shared print macros, the multicore-safe queue, a warning, and a
// binary packet. Build with these flags for the whole project (platformio.ini build_flags):
//   -DENABLE_SERIAL_OUTPUT_QUEUE -DENABLE_WARNING_LOG -DENABLE_DEBUG_SERIAL

#include <Arduino.h>
#include <shared_debug.h>
#include <serial_output.h>
#include <warning_log.h>

static uint8_t frame[64];

void setup() {
    Serial.begin(115200);
    foundling::serial_output().begin();   // core 0, before any other core starts printing
    Serial_println("foundling serial_output example");
    Debug_printf("debug output is %s\r\n", "on");
}

void loop() {
    static uint32_t last = 0;
    if (millis() - last > 1000) {
        last = millis();
        Serial_printf("tick %lu\r\n", (unsigned long)last);

        if ((last / 1000) % 5 == 0)
            Warn_printf("example warning at %lu ms\r\n", (unsigned long)last);

        // binary data goes in a packet so text can't interleave with it
        foundling::SerialPacket packet;
        if (packet) {
            packet.print("==START-FRAME==");
            packet.write(frame, sizeof frame);
            packet.print("==END-FRAME==");
            packet.finish();
        }
    }

    foundling::serial_output().drain();   // core 0's loop sends what's queued
}
