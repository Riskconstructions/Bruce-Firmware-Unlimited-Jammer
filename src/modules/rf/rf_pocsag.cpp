#include "rf_pocsag.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

static float pc_freq = 433.92;

// POCSAG is a pager protocol using NRZI encoding at 1200/2400 bps
// Bits: 0 = 1010, 1 = 0011 (differential encoding)
void rf_pocsag_send() {
    while (true) {
        options = {
            {"Start", []() { returnToMenu = false; }},
            {"Frequency: " + String(pc_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int txpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            txpin = bruceConfigPins.CC1101_bus.io0;
            if (!initRfModule("tx", pc_freq)) return;
        } else {
            txpin = bruceConfigPins.rfTx;
            if (!initRfModule("tx")) return;
        }

        pinMode(txpin, OUTPUT);
        setMHZ(pc_freq);

        // POCSAG preamble: alternating 1010... for 16 bits (sync)
        // Then send a test pager address + message
        uint32_t addr = 1234567; // example pager address

        // Preamble
        for (int i = 0; i < 32 && !check(EscPress); i++) {
            digitalWrite(txpin, i & 1 ? HIGH : LOW);
            delayMicroseconds(1042); // ~1200 bps
        }

        // Batch 1: idle, address, function (simplified test frame)
        for (int frame = 0; frame < 4 && !check(EscPress); frame++) {
            uint32_t code = (addr & 0x1FFFFF) | (frame << 27); // simplified
            for (int bit = 31; bit >= 0; bit--) {
                bool b = (code >> bit) & 1;
                digitalWrite(txpin, b ? HIGH : LOW);
                delayMicroseconds(1042);
            }
        }

        displayRedStripe("POCSAG sent",
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);
        delay(1000);

        digitalWrite(txpin, LOW);
        deinitRfModule();
    }
}

void rf_pocsag_read() {
    while (true) {
        options = {
            {"Start", []() { returnToMenu = false; }},
            {"Frequency: " + String(pc_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int rxpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            rxpin = bruceConfigPins.CC1101_bus.io0;
            if (!initRfModule("rx", pc_freq)) return;
        } else {
            rxpin = bruceConfigPins.rfRx;
            if (!initRfModule("rx")) return;
        }

        pinMode(rxpin, INPUT);
        setMHZ(pc_freq);

        displayRedStripe("POCSAG Read: Listening...",
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);

        // Sample incoming POCSAG NRZI signal
        for (int i = 0; i < 1000 && !check(EscPress); i++) {
            int val = digitalRead(rxpin);
            if (i % 50 == 0) {
                displayRedStripe("POCSAG: " + String(val),
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
            }
            delayMicroseconds(1042);
        }

        deinitRfModule();
    }
}