#include "rf_wardriver.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

// Subdriving / Wardriver — sweep common Sub-GHz ISM bands
// logging where signal activity is detected
struct BandScan {
    float center;
    const char* label;
};

static const BandScan bands[] = {
    {315.0f,  "315 MHz"},
    {433.92f, "433.92 MHz"},
    {868.3f,  "868 MHz"},
    {915.0f,  "915 MHz"},
};

static const int BAND_COUNT = sizeof(bands) / sizeof(bands[0]);

void rf_wardriver() {
    while (true) {
        options = {
            {"Start sweep", []() { returnToMenu = false; }},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int rxpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            rxpin = bruceConfigPins.CC1101_bus.io0;
        } else {
            rxpin = bruceConfigPins.rfRx;
        }

        pinMode(rxpin, INPUT);

        int activeBands = 0;
        for (int b = 0; b < BAND_COUNT && !check(EscPress); b++) {
            if (!initRfModule("rx", bands[b].center)) continue;

            displayRedStripe(
                "Wardriver: " + String(bands[b].label),
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);

            uint32_t start = millis();
            uint32_t samples = 0, highs = 0;
            while (millis() - start < 800 && !check(EscPress)) {
                int v = digitalRead(rxpin);
                samples++;
                if (v) highs++;
                delayMicroseconds(100);
            }

            float duty = samples ? (float)highs / (float)samples : 0.0f;
            if (duty > 0.02f && duty < 0.98f) {
                activeBands++;
                displayRedStripe(
                    "Wardriver: ACTIVE " + String(bands[b].label),
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
                delay(400);
            }

            deinitRfModule();
        }

        String summary = activeBands == 0
            ? "Wardriver: No bands active"
            : "Wardriver: " + String(activeBands) + " band(s) active";
        displayRedStripe(summary,
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);
        delay(1200);
    }
}