#include "rf_ham_radio.h"
#include "rf_utils.h"
#include "core/display.h"
#include "core/sd_functions.h"
#include <globals.h>

// Ham Radio Receiver — 70cm amateur radio receiver
// Real-time S-meter, spectrum sweep view, and channel manager

struct HamChannel {
    float freq;
    const char* name;
    bool enabled;
};

// 70cm amateur band plan (ITU Region 2 default; 420–450 MHz)
static HamChannel defaultChannels[] = {
    {432.100f, "70cm CW",   true},
    {432.500f, "70cm SSB",  true},
    {433.000f, "70cm FM",   true},
    {435.000f, "70cm Sat",  true},
    {438.000f, "70cm Data", true},
    {440.000f, "70cm FM Rpt", true},
    {445.000f, "70cm Link", true},
};
static const int CHANNEL_COUNT = sizeof(defaultChannels) / sizeof(defaultChannels[0]);

// Spectrum sweep points across 70cm band (420–450 MHz)
static const float SPECTRUM_FREQS[] = {
    420.0f, 425.0f, 430.0f, 435.0f, 440.0f,
    445.0f, 450.0f
};
static const int SPECTRUM_COUNT = sizeof(SPECTRUM_FREQS) / sizeof(SPECTRUM_FREQS[0]);

static int selectedChannel = 0;

static float readSignalStrength(float freqMHz) {
    if (!initRfModule("rx", freqMHz)) return -120.0f;

    int rxpin;
    if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
        rxpin = bruceConfigPins.CC1101_bus.io0;
    } else {
        rxpin = bruceConfigPins.rfRx;
    }
    pinMode(rxpin, INPUT);

    uint32_t start = millis();
    uint32_t samples = 0, highs = 0;
    while (millis() - start < 200 && !check(EscPress)) {
        int v = digitalRead(rxpin);
        samples++;
        if (v) highs++;
        delayMicroseconds(50);
    }

    deinitRfModule();

    float duty = samples ? (float)highs / (float)samples : 0.0f;
    return -120.0f + duty * 90.0f;
}

static int dbmToSMeter(float dbm) {
    if (dbm <= -120) return 0;
    if (dbm >= -30) return 9;
    int s = (int)((dbm + 120.0f) / 10.0f);
    if (s < 0) s = 0;
    if (s > 9) s = 9;
    return s;
}

static void drawSMeter(int sLevel, const char* label) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.drawString(label, 10, 10);

    int barX = 10, barY = 100, barW = 220, barH = 40;
    tft.drawRect(barX, barY, barW, barH, TFT_WHITE);
    int unitW = barW / 9;
    for (int i = 0; i < 9; i++) {
        tft.drawRect(barX + i * unitW, barY, unitW, barH, TFT_DARKGREY);
    }
    int fillW = (sLevel * barW) / 9;
    if (fillW > 0) tft.fillRect(barX, barY, fillW, barH, TFT_GREEN);

    char buf[32];
    snprintf(buf, sizeof(buf), "S-%d", sLevel);
    tft.setTextSize(1);
    tft.drawString(buf, 10, 150);
}

static void drawSpectrum(float* strengths) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(1);
    tft.drawString("70cm Spectrum Sweep", 10, 10);

    int originX = 30, originY = 140, width = 200, height = 80;
    tft.drawRect(originX, originY - height, width, height, TFT_WHITE);

    for (int i = 0; i < SPECTRUM_COUNT; i++) {
        int x = originX + (i * width) / (SPECTRUM_COUNT - 1);
        int barH = (int)((strengths[i] + 120.0f) / 90.0f * height);
        if (barH < 0) barH = 0;
        if (barH > height) barH = height;
        tft.drawLine(x, originY, x, originY - barH, TFT_CYAN);

        char freqBuf[16];
        snprintf(freqBuf, sizeof(freqBuf), "%.0f", SPECTRUM_FREQS[i]);
        tft.drawString(freqBuf, x - 10, originY + 5);
    }

    tft.drawString("MHz", 10, originY - height - 15);
    tft.drawString("Esc=Back", 180, 220);
}

static void channelManager() {
    while (true) {
        options = {};
        for (int i = 0; i < CHANNEL_COUNT; i++) {
            String label = String(defaultChannels[i].name) + " " +
                           String(defaultChannels[i].freq, 3) + " MHz" +
                           (defaultChannels[i].enabled ? "" : " [OFF]");
            options.push_back({
                label,
                [i]() {
                    defaultChannels[i].enabled = !defaultChannels[i].enabled;
                }
            });
        }
        options.push_back({"Back", []() { returnToMenu = true; }});

        loopOptions(options);
        if (returnToMenu) {
            returnToMenu = false;
            return;
        }
    }
}

void rf_ham_radio() {
    while (true) {
        options = {
            {"S-Meter", []() { returnToMenu = false; }},
            {"Spectrum Sweep", []() { returnToMenu = false; }},
            {"Channel Manager", []() { returnToMenu = false; }},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        // S-Meter mode: real-time signal strength on selected channel
        options = {{"Back to Menu", []() { returnToMenu = true; }}};
        while (!check(EscPress) && !returnToMenu) {
            const HamChannel& ch = defaultChannels[selectedChannel];
            if (!ch.enabled) {
                displayRedStripe("Channel disabled",
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
                delay(500);
                break;
            }
            float dbm = readSignalStrength(ch.freq);
            int s = dbmToSMeter(dbm);
            drawSMeter(s, ch.name);
            delay(200);
        }
        returnToMenu = false;

        // Spectrum Sweep mode: sweep 70cm band and draw bar graph
        float strengths[SPECTRUM_COUNT] = {0};
        for (int i = 0; i < SPECTRUM_COUNT && !check(EscPress); i++) {
            strengths[i] = readSignalStrength(SPECTRUM_FREQS[i]);
        }
        drawSpectrum(strengths);
        delay(1500);

        // Channel Manager: enable/disable channels
        channelManager();
    }
}