#include "flasher_controller.h"
#include "cc_interface.h"
#include <LittleFS.h>
#include <freertos/semphr.h>
#include <atomic>

// --- CONFIGURATION ---
const uint32_t CHUNK_SIZE = 1024;

// --- GLOBALS (Internal) ---
static SemaphoreHandle_t statusMutex;
static std::atomic<bool> isFlashing{false};
static volatile int globalPercent = 0;
static String globalStatusMsg = "System ready.";

// --- HELPER CLASSES & FUNCTIONS ---

String addrStr(uint32_t addr) {
    String s = String(addr, HEX); s.toUpperCase();
    while(s.length() < 4) s = "0" + s;
    return "0x" + s;
}

void updateStatus(String msg, int pct = -1) {
    if(xSemaphoreTake(statusMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        globalStatusMsg = msg;
        if(pct >= 0) globalPercent = pct;
        xSemaphoreGive(statusMutex);
    }
}

// NEW: Detailed Error Report
// expected = What is in the file (Should be)
// actual   = What was read from chip (Is)
void reportMismatch(uint32_t baseAddr, uint8_t* expected, uint8_t* actual, int len) {
    for(int i=0; i<len; i++) {
        if(expected[i] != actual[i]) {
            String sExp = String(expected[i], HEX); sExp.toUpperCase();
            if(sExp.length() < 2) sExp = "0" + sExp;
            
            String sAct = String(actual[i], HEX); sAct.toUpperCase();
            if(sAct.length() < 2) sAct = "0" + sAct;
            
            // Format: "Mismatch @ 0x1234 (Exp: AA, Act: FF)"
            updateStatus("Error: Mismatch @ " + addrStr(baseAddr+i) + 
                         " (Exp:" + sExp + " Act:" + sAct + ")");
            return;
        }
    }
    // Fallback if memcmp failed but we found no byte diff (rare)
    updateStatus("Error: Verify Fail @ " + addrStr(baseAddr));
}

// --- FLASH JOBS ---

struct FlasherJob {
    FlasherOperation operation;
    uint32_t cc2510Size;
};

static FlasherJob activeJob;

static bool compareImage(File &image, uint8_t chipId, int startPercent) {
    uint8_t expected[CHUNK_SIZE];
    uint8_t actual[CHUNK_SIZE];
    const size_t size = image.size();
    for (size_t addr = 0; addr < size;) {
        const size_t len = min(sizeof(expected), size - addr);
        if (image.read(expected, len) != len) {
            updateStatus("Error: Cannot read image @ " + addrStr(addr));
            return false;
        }
        cc.read_code_memory(addr, len, actual);
        if (memcmp(expected, actual, len) != 0) {
            reportMismatch(addr, expected, actual, len);
            return false;
        }
        addr += len;
        updateStatus("BUSY: Verifying @ " + addrStr(addr), startPercent + addr * (100 - startPercent) / size);
        vTaskDelay(1);
    }
    if ((cc.read_chip_id() >> 8) != chipId) {
        updateStatus("Error: Target disconnected during verification");
        return false;
    }
    return true;
}

static void dumpTarget(uint8_t chipId, size_t size) {
    File dump = LittleFS.open("/dump.part", "w");
    if (!dump) { updateStatus("Error: Cannot create dump"); return; }

    uint8_t buffer[CHUNK_SIZE];
    for (size_t addr = 0; addr < size;) {
        const size_t len = min(sizeof(buffer), size - addr);
        cc.read_code_memory(addr, len, buffer);
        if (dump.write(buffer, len) != len) {
            updateStatus("Error: Cannot save dump @ " + addrStr(addr));
            return;
        }
        addr += len;
        updateStatus("BUSY: Reading @ " + addrStr(addr), addr * 50 / size);
        vTaskDelay(1);
    }
    dump.close();
    dump = LittleFS.open("/dump.part", "r");
    if (!dump || dump.size() != size) { updateStatus("Error: Incomplete dump"); return; }
    if (!compareImage(dump, chipId, 50)) return;
    dump.close();
    if (!LittleFS.rename("/dump.part", "/dump.bin")) { updateStatus("Error: Cannot publish dump"); return; }
    updateStatus("DUMP_READY", 100);
}

static bool programImage(File &image, uint8_t chipId) {
    updateStatus("BUSY: Erasing chip...", 0);
    if (const char *error = cc.erase_chip(chipId)) {
        updateStatus(String("Error: ") + error);
        return false;
    }
    if (cc.clock_init(chipId) != 0) {
        updateStatus("Error: Target not ready after erase");
        return false;
    }

    uint8_t buffer[CHUNK_SIZE];
    const size_t size = image.size();
    for (size_t addr = 0; addr < size;) {
        const size_t len = min(sizeof(buffer), size - addr);
        if (image.read(buffer, len) != len) {
            updateStatus("Error: Cannot read firmware @ " + addrStr(addr));
            return false;
        }
        if (cc.write_code_memory(addr, buffer, len, chipId) != 0) {
            updateStatus("Error: Write failed @ " + addrStr(addr));
            return false;
        }
        addr += len;
        updateStatus("BUSY: Writing @ " + addrStr(addr), addr * 50 / size);
        vTaskDelay(1);
    }
    if (!image.seek(0)) { updateStatus("Error: Cannot rewind firmware"); return false; }
    return true;
}

static void runFlasherJob(const FlasherJob &job) {
    const uint8_t chipId = cc.enable_cc_debug() >> 8;
    const uint8_t status = cc.get_status_byte();
    if (chipId == 0 || chipId == 0xff || status == 0xff) {
        updateStatus("Error: No target detected");
        return;
    }
    if (status & 0x04) { updateStatus("Error: Chip is locked"); return; }
    if (job.cc2510Size && chipId != CC2510_CHIP_ID) {
        updateStatus("Error: Connected target is not a CC2510");
        return;
    }
    if (cc.clock_init(chipId) != 0) { updateStatus("Error: Target clock not ready"); return; }

    uint32_t capacity = 0;
    if (chipId == CC2510_CHIP_ID || job.operation == FlasherOperation::Dump) {
        capacity = cc.detect_flash_size(chipId, job.cc2510Size);
        if (!capacity) { updateStatus("Error: Select CC2510F8, F16 or F32"); return; }
    }
    if (job.operation == FlasherOperation::Dump) {
        dumpTarget(chipId, capacity);
        return;
    }

    File image = LittleFS.open("/firmware.bin", "r");
    if (!image || image.size() == 0) { updateStatus("Error: Firmware missing or empty"); return; }
    if (capacity && image.size() > capacity) { updateStatus("Error: Image exceeds selected flash size"); return; }

    const bool flash = job.operation == FlasherOperation::Flash;
    if (flash && !programImage(image, chipId)) return;
    if (!compareImage(image, chipId, flash ? 50 : 0)) return;

    if (flash) {
        image.close();
        LittleFS.remove("/firmware.bin");
        cc.reset_cc();
        updateStatus("Success: Flash & Verify OK!", 100);
    } else {
        updateStatus("Success: Chip identical!", 100);
    }
}

static void flasherTask(void *) {
    // Unwind file handles and buffers before FreeRTOS deletes this task.
    runFlasherJob(activeJob);
    isFlashing = false;
    vTaskDelete(nullptr);
}

// --- PUBLIC INTERFACE ---

void initFlasherController() {
    statusMutex = xSemaphoreCreateMutex();
}

String getStatusJSON() {
    String msgCopy;
    int pctCopy;
    if(xSemaphoreTake(statusMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        msgCopy = globalStatusMsg;
        pctCopy = globalPercent;
        xSemaphoreGive(statusMutex);
    } else {
        msgCopy = "Busy/Timeout"; pctCopy = 0;
    }
    return "{\"msg\":\"" + msgCopy + "\",\"pct\":" + String(pctCopy) + "}";
}

bool isSystemBusy() {
    return isFlashing;
}

bool startFlasherTask(FlasherOperation operation, uint32_t cc2510Size) {
    if (isFlashing.exchange(true)) return false;
    activeJob = {operation, cc2510Size};
    updateStatus("BUSY: Connecting to target...", 0);
    if (xTaskCreate(flasherTask, "CC-Flasher", 8192, nullptr, 1, nullptr) == pdPASS) return true;
    updateStatus("Error: Cannot start flash task", 0);
    isFlashing = false;
    return false;
}

bool actionLockChip() {
    if (isFlashing.exchange(true)) return false;
    updateStatus("BUSY: Setting lock bits...", 0);
    const uint8_t chipId = cc.enable_cc_debug() >> 8;
    bool ok = chipId != 0 && chipId != 0xff && cc.clock_init(chipId) == 0;
    if (ok) {
        cc.set_lock_byte(0x00, chipId);
        cc.enable_cc_debug();
        uint8_t status = cc.get_status_byte();
        ok = status != 0xff && (status & 0x04);
        cc.reset_cc();
    }
    updateStatus(ok ? "Success: Chip locked!" : "Error: Could not confirm chip lock", ok ? 100 : 0);
    isFlashing = false;
    return ok;
}

const char *actionEraseChip() {
    if (isFlashing.exchange(true)) return "BUSY";
    updateStatus("BUSY: Starting chip erase...", 0);
    const uint8_t chipId = cc.enable_cc_debug() >> 8;
    const char *error = (!chipId || chipId == 0xff) ? "No target detected" : cc.erase_chip(chipId);
    if (error) updateStatus(String("Error: ") + error, 0);
    else updateStatus("Success: Chip erased & unlocked!", 100);
    isFlashing = false;
    return error;
}
