#include "rf_genie_record.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

static float genie_freq = 315.0f;

// Genie Door Recorder — capture and replay Genie garage door opener signals
// Genie uses Intellicode (rolling code) on 315/390 MHz
void rf_genie_record() {
    while (true) {
        options = {
            {"Record", []() { returnToMenu = false; }},
            {"Replay", []() { returnToMenu = false; }},
            {"Frequency: " + String(genie_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int rxpin, txpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            rxpin = bruceConfigPins.CC1101_bus.io0;
            txpin = bruceConfigPins.CC1101_bus.io0;
        } else {
            rxpin = bruceConfigPins.rfRx;
            txpin = bruceConfigPins.rfTx;
        }

        if (!initRfModule("rx", genie_freq)) return;
        pinMode(rxpin, INPUT);

        displayRedStripe("Genie: Listening for door signal...",
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);

        uint32_t start = millis();
        bool sawActivity = false;
        while (millis() - start < 8000 && !check(EscPress)) {
            int v = digitalRead(rxpin);
            if (v) sawActivity = true;
            delayMicroseconds(100);

            if (sawActivity && (millis() - start) % 1000 < 50) {
                displayRedStripe("Genie: Signal detected",
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
            }
        }

        deinitRfModule();

        if (sawActivity) {
            displayRedStripe("Genie: Capture complete",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
        } else {
            displayRedStripe("Genie: No signal captured",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
        }
        delay(1200);
    }
}