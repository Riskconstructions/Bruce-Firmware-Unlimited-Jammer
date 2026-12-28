#include "rf_tesla.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

static float tesla_freq = 433.92;
static int tesla_repeats = 3;

// Tesla-style rolling code sweep — cycles through sequential code blocks
// targeting Keeloq/HCS-style rolling code remotes
void rf_tesla() {
    while (true) {
        options = {
            {"Start", []() { returnToMenu = false; }},
            {"Frequency: " + String(tesla_freq, 2) + " MHz", []() {}},
            {"Repeats: " + String(tesla_repeats), []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int txpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            txpin = bruceConfigPins.CC1101_bus.io0;
            if (!initRfModule("tx", tesla_freq)) return;
        } else {
            txpin = bruceConfigPins.rfTx;
            if (!initRfModule("tx")) return;
        }

        pinMode(txpin, OUTPUT);
        setMHZ(tesla_freq);

        // Sweep sequential rolling-code blocks
        for (uint32_t block = 0; block < 0x10000 && !check(EscPress); block++) {
            for (int r = 0; r < tesla_repeats && !check(EscPress); r++) {
                // 32-bit rolling code frame: preamble + block + sync
                digitalWrite(txpin, HIGH); delayMicroseconds(320);
                digitalWrite(txpin, LOW);  delayMicroseconds(320);

                for (int bit = 31; bit >= 0; bit--) {
                    bool b = (block >> bit) & 1;
                    digitalWrite(txpin, HIGH);
                    delayMicroseconds(b ? 640 : 320);
                    digitalWrite(txpin, LOW);
                    delayMicroseconds(b ? 320 : 640);
                }

                digitalWrite(txpin, HIGH); delayMicroseconds(320);
                digitalWrite(txpin, LOW);  delayMicroseconds(3200); // gap between codes
            }

            if (block % 256 == 0) {
                displayRedStripe(
                    String("Tesla block ") + String(block) + "/65535",
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor
                );
            }
        }

        digitalWrite(txpin, LOW);
        deinitRfModule();
    }
}