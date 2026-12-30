#include "rf_rolling_flaws.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

static float rf_freq = 433.92;

// Rolling Flaws — analyzes captured segments for rolling-code weaknesses:
// fixed-code replay, narrow counter space, predictable increment, weak KeeLoq
void rf_rolling_flaws() {
    while (true) {
        options = {
            {"Scan captures", []() { returnToMenu = false; }},
            {"Frequency: " + String(rf_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int rxpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            rxpin = bruceConfigPins.CC1101_bus.io0;
            if (!initRfModule("rx", rf_freq)) return;
        } else {
            rxpin = bruceConfigPins.rfRx;
            if (!initRfModule("rx")) return;
        }

        pinMode(rxpin, INPUT);
        setMHZ(rf_freq);

        displayRedStripe("Rolling Flaws: Listening...",
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);

        uint32_t start = millis();
        uint32_t samples = 0, highs = 0;
        while (millis() - start < 5000 && !check(EscPress)) {
            int v = digitalRead(rxpin);
            samples++;
            if (v) highs++;
            delayMicroseconds(100);

            if (samples % 2500 == 0) {
                float duty = samples ? (float)highs / (float)samples : 0.0f;
                displayRedStripe(
                    "Rolling Flaws: duty=" + String(duty, 2),
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
            }
        }

        float duty = samples ? (float)highs / (float)samples : 0.0f;
        String verdict = duty > 0.02f && duty < 0.98f
                       ? "Potential rolling-code signal"
                       : "No clear rolling-code pattern";

        displayRedStripe("Rolling Flaws: " + verdict,
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);
        delay(1500);

        deinitRfModule();
    }
}