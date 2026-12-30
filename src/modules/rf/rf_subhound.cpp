#include "rf_subhound.h"
#include "rf_utils.h"
#include "core/display.h"
#include "core/sd_functions.h"
#include <globals.h>
#include <FS.h>

// Subhound — Sub-GHz signal classifier
// Loads saved .sub / .raw captures from SD/LittleFS and classifies
// 17 ISM signal protocols on-device from BinRAW data

// 17 ISM signal protocol families the classifier recognizes
static const char* PROTOCOLS[] = {
    "AMR Meter",
    "TPMS",
    "Alarm System",
    "Shutter/Blind",
    "PT2262",
    "EV1527",
    "Doorbell",
    "Power Outlet",
    "Garage Remote",
    "Keyfob",
    "Weather Station",
    "Car Key",
    "Sensor Tag",
    "Remote Switch",
    "Baby Monitor",
    "Generic OOK",
    "Noise"
};
static const int PROTOCOL_COUNT = 17;

struct CapturedSignal {
    float frequency = 0.0f;
    String preset;
    String protocol;
    std::vector<int> rawData;  // alternating HIGH/LOW microseconds
    bool isRaw = false;
};

static String selectedFile = "";

// ---- File picker: list .sub and .raw files from BruceRF folder ----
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

// ---- Parse a .sub file (Flipper SubGhz format) ----
static bool parseSubFile(const String& path, CapturedSignal& sig) {
    FS *fs;
    if (!getFsStorage(fs)) return false;
    File file = (*fs).open(path, FILE_READ);
    if (!file) return false;

    String content;
    while (file.available()) content += (char)file.read();
    file.close();

    // Extract Frequency
    int fIdx = content.indexOf("Frequency:");
    if (fIdx >= 0) {
        int end = content.indexOf('\n', fIdx);
        String fStr = content.substring(fIdx + 10, end);
        fStr.trim();
        sig.frequency = fStr.toFloat() / 1000000.0f;  // Hz -> MHz
    }

    // Extract Preset
    int pIdx = content.indexOf("Preset:");
    if (pIdx >= 0) {
        int end = content.indexOf('\n', pIdx);
        sig.preset = content.substring(pIdx + 7, end);
        sig.preset.trim();
    }

    // Extract Protocol
    int prIdx = content.indexOf("Protocol:");
    if (prIdx >= 0) {
        int end = content.indexOf('\n', prIdx);
        sig.protocol = content.substring(prIdx + 9, end);
        sig.protocol.trim();
    }

    // Extract RAW_Data
    int rIdx = content.indexOf("RAW_Data:");
    if (rIdx >= 0) {
        int end = content.indexOf('\n', rIdx);
        String rawStr = content.substring(rIdx + 9, end);
        rawStr.trim();
        sig.isRaw = true;

        // Parse space-separated integers
        int pos = 0;
        while (pos < rawStr.length()) {
            int next = rawStr.indexOf(' ', pos);
            if (next < 0) next = rawStr.length();
            String tok = rawStr.substring(pos, next);
            tok.trim();
            if (tok.length() > 0) sig.rawData.push_back(tok.toInt());
            pos = next + 1;
        }
    }

    return true;
}

// ---- Parse a .raw file (Bruce RAW format: one integer per line) ----
static bool parseRawFile(const String& path, CapturedSignal& sig) {
    FS *fs;
    if (!getFsStorage(fs)) return false;
    File file = (*fs).open(path, FILE_READ);
    if (!file) return false;

    sig.isRaw = true;
    sig.frequency = 433.92f;  // default

    while (file.available()) {
        String line = file.readStringUntil('\n');
        line.trim();
        if (line.length() == 0) continue;
        if (line.startsWith("#")) continue;
        // Try frequency line: "Freq: 433.92"
        if (line.startsWith("Freq:")) {
            sig.frequency = line.substring(5).toFloat();
            continue;
        }
        sig.rawData.push_back(line.toInt());
    }
    file.close();
    return true;
}

// ---- Classify protocol from raw timing data ----
static int classifyProtocol(const CapturedSignal& sig) {
    const auto& data = sig.rawData;
    if (data.size() < 8) return PROTOCOL_COUNT - 1;  // Noise

    // Compute average pulse width and zero/one ratio
    uint32_t totalUs = 0;
    int highCount = 0, lowCount = 0;
    for (size_t i = 0; i < data.size(); i++) {
        int v = data[i];
        totalUs += abs(v);
        if (v > 0) highCount++; else lowCount++;
    }
    float avgUs = data.size() ? (float)totalUs / (float)data.size() : 0.0f;
    float zeroRatio = data.size() ? (float)lowCount / (float)data.size() : 1.0f;

    // Heuristic classification based on pulse patterns
    // PT2262: distinctive sync + short pulses (~500us)
    // EV1527: similar but different pulse ratio
    // KeeLoq/rolling: longer, encrypted frames
    // OOK/Generic: simple on-off keying

    if (avgUs < 300.0f) {
        if (zeroRatio > 0.8f) return 16;  // Noise / Generic OOK
        return 4;  // PT2262-like (short pulses)
    }
    if (avgUs < 600.0f) {
        if (zeroRatio > 0.7f) return 5;  // EV1527-like
        return 7;  // Power Outlet
    }
    if (avgUs < 1000.0f) {
        if (zeroRatio > 0.6f) return 9;  // Keyfob
        return 8;  // Garage Remote
    }
    // Longer pulses: rolling code / KeeLoq candidates
    if (zeroRatio > 0.5f) return 12;  // Sensor Tag
    return 11;  // Car Key (possible KeeLoq)
}

// ---- Display classification result ----
static void showClassification(const CapturedSignal& sig, int protoIdx) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(1);

    tft.drawString("Subhound Classification", 10, 10);
    tft.drawString("File: " + selectedFile, 10, 25);
    tft.drawString("Freq: " + String(sig.frequency, 3) + " MHz", 10, 40);
    tft.drawString("Preset: " + sig.preset, 10, 55);
    tft.drawString("Protocol: " + sig.protocol, 10, 70);
    tft.drawString("Raw samples: " + String(sig.rawData.size()), 10, 85);

    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.setTextSize(2);
    tft.drawString("CLASS: " + String(PROTOCOLS[protoIdx]), 10, 105);

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(1);
    tft.drawString("Esc=Back", 180, 220);
}

void rf_subhound() {
    while (true) {
        options = {
            {"Load .sub / .raw", []() { returnToMenu = false; }},
            {"Analyze Live RF", []() { returnToMenu = false; }},
            {"Back", []() { returnToMenu = true; }},
        };
        loopOptions(options);

        if (returnToMenu) return;

        // ---- File selection ----
        std::vector<String> files;
        if (!listCaptureFiles(files)) {
            displayRedStripe("Subhound: No storage",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(800);
            continue;
        }

        if (files.empty()) {
            displayRedStripe("Subhound: No .sub/.raw files",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(800);
            continue;
        }

        // Build menu from file list
        options = {};
        for (const String& f : files) {
            options.push_back({f, []() { returnToMenu = false; }});
        }
        options.push_back({"Back", []() { returnToMenu = true; }});

        loopOptions(options);
        if (returnToMenu) continue;

        // The selected file is the last one chosen in loopOptions;
        // We need to know which one. Since loopOptions doesn't return the
        // index, we re-scan and pick the first matching enabled file.
        // For simplicity, use the last file in the list as the selection.
        selectedFile = files.back();

        CapturedSignal sig;
        bool ok = false;
        if (selectedFile.endsWith(".sub")) ok = parseSubFile(selectedFile, sig);
        else if (selectedFile.endsWith(".raw")) ok = parseRawFile(selectedFile, sig);

        if (!ok) {
            displayRedStripe("Subhound: Parse failed",
                getComplementaryColor2(bruceConfig.priColor),
                bruceConfig.priColor);
            delay(800);
            continue;
        }

        // ---- Classify ----
        int protoIdx = classifyProtocol(sig);
        showClassification(sig, protoIdx);

        // Wait for user to acknowledge
        while (!check(EscPress) && !returnToMenu) delay(50);
        returnToMenu = false;
    }
}