#include "rf_wardriver.h"
#include "rf_utils.h"
#include "core/display.h"
#include "core/sd_functions.h"
#include <globals.h>
#include <TinyGPS++.h>

// Subdriving / Wardriver — continuously sweep common Sub-GHz ISM bands
// logging where signal activity is detected, with GPS coordinates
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

static TinyGPSPlus gps;
static HardwareSerial GPSserial = HardwareSerial(2);

static bool begin_gps() {
    pinMode(bruceConfigPins.gps_bus.rx, INPUT);
    GPSserial.begin(
        bruceConfigPins.gpsBaudrate, SERIAL_8N1,
        bruceConfigPins.gps_bus.rx, bruceConfigPins.gps_bus.tx
    );

    int count = 0;
    displayRedStripe("Wardriver: Waiting for GPS data...",
        getComplementaryColor2(bruceConfig.priColor),
        bruceConfig.priColor);
    while (GPSserial.available() <= 0) {
        if (check(EscPress)) {
            GPSserial.end();
            return false;
        }
        displayRedStripe("Wardriver: Waiting GPS: " + String(count) + "s",
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);
        count++;
        delay(1000);
        if (count > 15) {
            displayRedStripe("Wardriver: GPS not found",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(800);
            GPSserial.end();
            return false;
        }
    }
    return true;
}

static void read_gps() {
    while (GPSserial.available() > 0) {
        gps.encode(GPSserial.read());
    }
}

static bool has_gps_fix() {
    return gps.location.isValid() && gps.satellites.value() >= 4;
}

static void log_signal_to_sd(const String& band, float duty, double lat, double lng) {
    FS *fs;
    if (!getFsStorage(fs)) return;

    if (!(*fs).exists("/BruceWardriving")) (*fs).mkdir("/BruceWardriving");

    String path = "/BruceWardriving/wardriver_log.csv";
    bool is_new_file = !(*fs).exists(path);
    File file = (*fs).open(path, is_new_file ? FILE_WRITE : FILE_APPEND);
    if (!file) return;

    if (is_new_file) {
        file.println("Timestamp,Band,DutyCycle,Latitude,Longitude,Satellites");
    }

    char buf[128];
    snprintf(
        buf, sizeof(buf),
        "%lu,%s,%.4f,%.6f,%.6f,%d\n",
        (unsigned long)millis(),
        band.c_str(),
        duty,
        lat,
        lng,
        (int)gps.satellites.value()
    );
    file.print(buf);
    file.close();
}

void rf_wardriver() {
    if (!begin_gps()) return;

    int rxpin;
    if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
        rxpin = bruceConfigPins.CC1101_bus.io0;
    } else {
        rxpin = bruceConfigPins.rfRx;
    }
    pinMode(rxpin, INPUT);

    displayRedStripe("Wardriver: Scanning... (Esc to stop)",
        getComplementaryColor2(bruceConfig.priColor),
        bruceConfig.priColor);

    while (!check(EscPress)) {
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
                read_gps();
                int v = digitalRead(rxpin);
                samples++;
                if (v) highs++;
                delayMicroseconds(100);
            }

            float duty = samples ? (float)highs / (float)samples : 0.0f;
            if (duty > 0.02f && duty < 0.98f) {
                activeBands++;
                read_gps();
                double lat = has_gps_fix() ? gps.location.lat() : 0.0;
                double lng = has_gps_fix() ? gps.location.lng() : 0.0;
                log_signal_to_sd(String(bands[b].label), duty, lat, lng);

                displayRedStripe(
                    "Wardriver: ACTIVE " + String(bands[b].label),
                    getComplementaryColor2(bruceConfig.priColor),
                    bruceConfig.priColor);
                delay(400);
            }

            deinitRfModule();
        }

        if (!check(EscPress)) {
            String summary = activeBands == 0
                ? "Wardriver: No bands active"
                : "Wardriver: " + String(activeBands) + " band(s) active";
            displayRedStripe(summary,
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(1000);
        }
    }

    GPSserial.end();
    deinitRfModule();
    displayRedStripe("Wardriver: Stopped",
        getComplementaryColor2(bruceConfig.priColor),
        bruceConfig.priColor);
    delay(800);
}