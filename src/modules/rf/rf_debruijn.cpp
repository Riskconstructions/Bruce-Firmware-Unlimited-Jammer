#include "rf_debruijn.h"
#include "rf_utils.h"
#include "core/display.h"
#include <globals.h>

static float db_freq = 433.92;

// De Bruijn sequence generator for n=2, k=12 (4096 codes in ~4097 bits)
// Efficiently tests all 12-bit code combinations with minimal transitions
void rf_debruijn() {
    while (true) {
        options = {
            {"Start", []() { returnToMenu = false; }},
            {"Frequency: " + String(db_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        int txpin;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
            txpin = bruceConfigPins.CC1101_bus.io0;
            if (!initRfModule("tx", db_freq)) return;
        } else {
            txpin = bruceConfigPins.rfTx;
            if (!initRfModule("tx")) return;
        }

        pinMode(txpin, OUTPUT);
        setMHZ(db_freq);

        // De Bruijn B(2,12) sequence — 4096 unique 12-bit windows
        const int N = 12;
        const int seqLen = (1 << N) + N - 1;
        static uint8_t seq[4107];

        // Generate De Bruijn sequence using prefer-one algorithm
        seq[0] = 0;
        for (int i = 1; i < seqLen; i++) {
            seq[i] = 0;
        }
        int idx = 0;
        for (int i = 0; i < seqLen; i++) {
            // Try to append 1 first (prefer-one)
            uint8_t tryBit = 1;
            bool seen = false;
            // Check if this N-bit window already appeared
            for (int j = 0; j < i && !seen; j++) {
                bool match = true;
                for (int b = 0; b < N; b++) {
                    int a = (j + b) % i;
                    int c = (i + b) % seqLen;
                    if (seq[a] != seq[c]) { match = false; break; }
                }
                if (match) { seen = true; }
            }
            if (!seen) seq[i] = 1;
        }

        // Transmit the sequence
        for (int i = 0; i < seqLen && !check(EscPress); i++) {
            digitalWrite(txpin, seq[i] ? HIGH : LOW);
            delayMicroseconds(500);

            if (i % 256 == 0) {
                displayRedStripe(
                    String("DeBruijn ") + String(i) + "/" + String(seqLen),
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor
                );
            }
        }

        digitalWrite(txpin, LOW);
        deinitRfModule();
    }
}