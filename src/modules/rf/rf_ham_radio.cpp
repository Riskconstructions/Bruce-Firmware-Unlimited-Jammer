#include "rf_ham_radio.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

// Ham Radio Receiver — monitor amateur radio Sub-GHz allocations
// (ITU Region-dependent; common 70cm/33cm/23cm-ish sub-GHz allocations)
struct HamBand {
    float center;
    const char* label;
};

static const HamBand hamBands[] = {
    {432.0f,  "70cm (432 MHz)"},
    {438.0f,  "70cm (438 MHz)"},
    {902.0f,  "33cm (902 MHz)"},
    {928.0f,  "33cm (928 MHz)"},
};

static const int HAM_BAND_COUNT = sizeof(hamBands) / sizeof(hamBands[0]);

void rf_ham_radio() {
    while (true) {
        options = {
            {"Monitor bands", []() { returnToMenu = false; }},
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
        for (int b = 0; b < HAM_BAND_COUNT && !check(EscPress); b++) {
            if (!initRfModule("rx", hamBands[b].center)) continue;

            displayRedStripe(
                "Ham Radio: " + String(hamBands[b].label),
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
            if (duty > 0.01f && duty < 0.99f) {
                activeBands++;
                displayRedStripe(
                    "Ham Radio: ACTIVE " + String(hamBands[b].label),
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
                delay(400);
            }

            deinitRfModule();
        }

        String summary = activeBands == 0
            ? "Ham Radio: No bands active"
            : "Ham Radio: " + String(activeBands) + " band(s) active";
        displayRedStripe(summary,
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);
        delay(1200);
    }
}