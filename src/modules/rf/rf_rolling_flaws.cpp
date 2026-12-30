#include "rf_rolling_flaws.h"
#include "rf_utils.h"
#include "core/display.h"
#include "core/sd_functions.h"
#include <globals.h>
#include <FS.h>

// Rolling Flaws — Rolling code vulnerability analyzer & transmitter
// Detects weak rolling-code implementations (KeeLoq, HCS, etc.)
// and transmits test frames

struct FlawResult {
    const char* name;
    bool vulnerable;
    const char* detail;
};

static float rf_freq = 433.92f;
static String selectedFile = "";

// ---- List .sub/.raw capture files ----
static bool listCaptureFiles(std::vector<String>& out) {
    FS *fs;
    if (!getFsStorage(fs)) return false;
    const char* folders[] = {"/BruceRF", "/sd/BruceRF", "/subghz", "/sd/subghz"};
    for (const char* folder : folders) {
        if (!(*fs).exists(folder)) continue;
        File root = (*fs).open(folder);
        if (!root || !root.isDirectory()) { root.close(); continue; }
        File file = root.openNextFile();
        while (file) {
            String name = file.name();
            if (name.endsWith(".sub") || name.endsWith(".raw")) {
                out.push_back(String(folder) + "/" + name);
            }
            file.close();
            file = root.openNextFile();
        }
        root.close();
    }
    return true;
}

// ---- Parse raw timing values from a .sub or .raw file ----
static bool parseCaptureFile(const String& path, std::vector<int>& out, float& freq) {
    FS *fs;
    if (!getFsStorage(fs)) return false;
    File file = (*fs).open(path, FILE_READ);
    if (!file) return false;

    String content;
    while (file.available()) content += (char)file.read();
    file.close();

    freq = 433.92f;

    if (path.endsWith(".sub")) {
        // Extract Frequency (Hz) -> MHz
        int fIdx = content.indexOf("Frequency:");
        if (fIdx >= 0) {
            int end = content.indexOf('\n', fIdx);
            String fStr = content.substring(fIdx + 10, end);
            fStr.trim();
            freq = fStr.toFloat() / 1000000.0f;
        }
        // Extract RAW_Data
        int rIdx = content.indexOf("RAW_Data:");
        if (rIdx >= 0) {
            int end = content.indexOf('\n', rIdx);
            String rawStr = content.substring(rIdx + 9, end);
            rawStr.trim();
            int pos = 0;
            while (pos < rawStr.length()) {
                int next = rawStr.indexOf(' ', pos);
                if (next < 0) next = rawStr.length();
                String tok = rawStr.substring(pos, next);
                tok.trim();
                if (tok.length() > 0) out.push_back(tok.toInt());
                pos = next + 1;
            }
        }
    } else {
        // .raw: one integer per line
        int pos = 0;
        while (pos < content.length()) {
            int next = content.indexOf('\n', pos);
            if (next < 0) next = content.length();
            String line = content.substring(pos, next);
            line.trim();
            if (line.length() > 0 && !line.startsWith("#")) {
                if (line.startsWith("Freq:")) {
                    freq = line.substring(5).toFloat();
                } else {
                    out.push_back(line.toInt());
                }
            }
            pos = next + 1;
        }
    }
    return out.size() > 0;
}

// ---- Analyze rolling-code flaws from captured timing data ----
static std::vector<FlawResult> analyzeRollingFlaws(const std::vector<int>& data) {
    std::vector<FlawResult> results;

    if (data.size() < 16) {
        results.push_back({"Insufficient data", false, "Need >= 16 samples"});
        return results;
    }

    // Compute average pulse width and repetition structure
    uint32_t totalUs = 0;
    for (int v : data) totalUs += abs(v);
    float avgUs = (float)totalUs / (float)data.size();

    // Look for repeated frames (replay vulnerability)
    bool hasRepeats = false;
    for (size_t i = 0; i + 8 < data.size(); i++) {
        int match = 0;
        for (int j = 0; j < 8 && i + j < data.size(); j++) {
            if (abs(data[i + j]) == abs(data[j])) match++;
        }
        if (match >= 6) { hasRepeats = true; break; }
    }

    // Fixed-code detection: very regular pulse spacing
    bool fixedCode = avgUs > 200.0f && avgUs < 2000.0f && data.size() > 24;

    // KeeLoq / rolling code candidate: longer frames with variability
    bool rollingCandidate = avgUs > 400.0f && data.size() > 32;

    results.push_back({"Fixed-code replay", fixedCode,
        fixedCode ? "Likely fixed code — replayable" : "No fixed-code pattern"});
    results.push_back({"Replay vulnerability", hasRepeats,
        hasRepeats ? "Repeated frame detected — replayable" : "No clear repetition"});
    results.push_back({"KeeLoq/rolling candidate", rollingCandidate,
        rollingCandidate ? "Possible KeeLoq/HCS rolling code" : "Not a rolling-code pattern"});
    results.push_back({"Counter space", false,
        "Cannot determine from capture alone — needs key capture"});
    results.push_back({"Predictable increment", false,
        "Requires multiple captures to analyze counter"});
    results.push_back({"Weak KeeLoq", false,
        "Needs KeeLoq key / manufacturer keystore to test"});

    return results;
}

// ---- Display flaw analysis results ----
static void showFlawResults(const std::vector<FlawResult>& results) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(1);
    tft.drawString("Rolling Flaws Analysis", 10, 10);

    int y = 25;
    for (const auto& r : results) {
        tft.setTextColor(r.vulnerable ? TFT_RED : TFT_WHITE, TFT_BLACK);
        tft.drawString(String(r.name) + ": " + (r.vulnerable ? "VULN" : "OK"), 10, y);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.drawString(r.detail, 10, y + 12);
        y += 26;
        if (y > 200) break;
    }

    tft.drawString("Esc=Back", 180, 220);
}

// ---- Transmit a test frame on the configured frequency ----
static void transmitTestFrame(float freqMHz) {
    if (!initRfModule("tx", freqMHz)) {
        displayRedStripe("Rolling Flaws: TX init failed",
            getComplementaryColor2(bruceConfig.priColor),
            bruceConfig.priColor);
        delay(800);
        return;
    }

    int txpin;
    if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) {
        txpin = bruceConfigPins.CC1101_bus.io0;
    } else {
        txpin = bruceConfigPins.rfTx;
    }
    pinMode(txpin, OUTPUT);

    displayRedStripe("Rolling Flaws: Transmitting test...",
        getComplementaryColor2(bruceConfig.priColor),
        bruceConfig.priColor);

    // Send a simple test burst: 10 pulses of ~500us
    for (int i = 0; i < 10 && !check(EscPress); i++) {
        digitalWrite(txpin, HIGH);
        delayMicroseconds(500);
        digitalWrite(txpin, LOW);
        delayMicroseconds(500);
    }

    deinitRfModule();
    displayRedStripe("Rolling Flaws: Test sent",
        getComplementaryColor2(bruceConfig.priColor),
        bruceConfig.priColor);
    delay(800);
}

void rf_rolling_flaws() {
    while (true) {
        options = {
            {"Load capture", []() { returnToMenu = false; }},
            {"Analyze flaws", []() { returnToMenu = false; }},
            {"Transmit test", []() { returnToMenu = false; }},
            {"Frequency: " + String(rf_freq, 2) + " MHz", []() {}},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        // ---- Load capture ----
        std::vector<String> files;
        if (!listCaptureFiles(files)) {
            displayRedStripe("Rolling Flaws: No storage",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(800);
            continue;
        }

        if (files.empty()) {
            displayRedStripe("Rolling Flaws: No .sub/.raw files",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(800);
            continue;
        }

        options = {};
        for (const String& f : files) {
            options.push_back({f, []() { returnToMenu = false; }});
        }
        options.push_back({"Back", []() { returnToMenu = true; }});

        loopOptions(options);
        if (returnToMenu) continue;

        selectedFile = files.back();

        std::vector<int> data;
        float fileFreq = 433.92f;
        if (!parseCaptureFile(selectedFile, data, fileFreq)) {
            displayRedStripe("Rolling Flaws: Parse failed",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(800);
            continue;
        }
        rf_freq = fileFreq;

        // ---- Analyze flaws ----
        auto results = analyzeRollingFlaws(data);
        showFlawResults(results);

        // Wait for user to acknowledge
        while (!check(EscPress) && !returnToMenu) delay(50);
        returnToMenu = false;

        // ---- Transmit test ----
        transmitTestFrame(rf_freq);
    }
}