#include "rf_rolljam_jammer.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

static float rjj_freq = 433.92;

// Rolljam/back Jammer — continuous jamming combined with rolljam/rollback
// Keeps the receiver desynchronized while cycling through older codes
void rf_rolljam_jammer() {
    while (true) {
        options = {
            {"Start", []() { returnToMenu = false; }},
            {"Frequency: " + String(rjj_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int txpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            txpin = bruceConfigPins.CC1101_bus.io0;
            if (!initRfModule("tx", rjj_freq)) return;
        } else {
            txpin = bruceConfigPins.rfTx;
            if (!initRfModule("tx")) return;
        }

        pinMode(txpin, OUTPUT);
        setMHZ(rjj_freq);

        // Continuous jamming interleaved with rollback code playback
        for (int cycle = 0; cycle < 20 && !check(EscPress); cycle++) {
            // Jam burst
            displayRedStripe("Rolljam/Jammer: Jamming...",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            for (int i = 0; i < 100 && !check(EscPress); i++) {
                digitalWrite(txpin, HIGH); delayMicroseconds(400);
                digitalWrite(txpin, LOW);  delayMicroseconds(400);
            }

            // Rollback code burst
            displayRedStripe("Rolljam/Jammer: Rollback",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            for (int code = 4095; code > 4095 - 64 && !check(EscPress); code--) {
                digitalWrite(txpin, HIGH); delayMicroseconds(320);
                digitalWrite(txpin, LOW);  delayMicroseconds(320);
                for (int bit = 11; bit >= 0; bit--) {
                    bool b = (code >> bit) & 1;
                    digitalWrite(txpin, HIGH);
                    delayMicroseconds(b ? 640 : 320);
                    digitalWrite(txpin, LOW);
                    delayMicroseconds(b ? 320 : 640);
                }
            }
        }

        digitalWrite(txpin, LOW);
        deinitRfModule();
    }
}