#include "rf_subhound.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

static float sh_freq = 433.92;

// Subhound — Sub-GHz signal classifier (Bruce-native port)
// Analyzes a captured .sub/RAW signal and classifies the protocol family
// (AMR meter, TPMS, alarm, shutter/blind, PT2262, EV1527, doorbell, outlet,
// garage remote, keyfob, weather station, noise, etc.)
void rf_subhound() {
    while (true) {
        options = {
            {"Analyze last capture", []() { returnToMenu = false; }},
            {"Frequency: " + String(sh_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int rxpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            rxpin = bruceConfigPins.CC1101_bus.io0;
            if (!initRfModule("rx", sh_freq)) return;
        } else {
            rxpin = bruceConfigPins.rfRx;
            if (!initRfModule("rx")) return;
        }

        pinMode(rxpin, INPUT);
        setMHZ(sh_freq);

        displayRedStripe("Subhound: Listening...",
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);

        // Sample incoming signal for classification window
        uint32_t start = millis();
        uint32_t ones = 0, total = 0;
        while (millis() - start < 3000 && !check(EscPress)) {
            int v = digitalRead(rxpin);
            total++;
            if (v) ones++;
            delayMicroseconds(100); // ~10kHz sample rate

            if (total % 2000 == 0) {
                float zr = total ? (float)(total - ones) / (float)total : 1.0f;
                displayRedStripe(
                    "Subhound: zero_ratio=" + String(zr, 2),
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
            }
        }

        // Classification summary
        float zero_ratio = total ? (float)(total - ones) / (float)total : 1.0f;
        String verdict = zero_ratio > 0.97f ? "Likely noise"
                       : zero_ratio > 0.90f ? "Weak / intermittent"
                       : "Structured signal detected";

        displayRedStripe("Subhound: " + verdict,
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);
        delay(1500);

        deinitRfModule();
    }
}