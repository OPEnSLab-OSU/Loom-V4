#pragma once

#include "Loom_WarningGuards.h"
#include "../../Loom_DebugFeatures.h"

LOOM_EXTERNAL_INCLUDE_BEGIN
#include <OPEnS_RTC.h>
LOOM_EXTERNAL_INCLUDE_END

#if !defined(LOOM_OPENS_RTC_PATCH_LEVEL) || LOOM_OPENS_RTC_PATCH_LEVEL < 1
#error "SDManager requires the hardened OPEnS_RTC dependency from Loom/dependencies."
#endif
LOOM_EXTERNAL_INCLUDE_BEGIN
#include <SPI.h>
#include <SdFat.h>
LOOM_EXTERNAL_INCLUDE_END

#include "../../Loom_Manager.h"
#include "../../Module.h"
#include "Utilities/Loom_SDUtils.h"

/**
 * Class used to manage interaction with the SD card read/writer on the Hypnos board
 *
 * @author Will Richards
 */
class SDManager : public Module {
  protected:
    /* These aren't used with the Hypnos */
    void measure() override {};
    void package() override {};

    void initialize() override {};
    void power_up() override {};
    void power_down() override {};

  public:
    /**
     * SDManager Constructor
     *
     * @param man Reference to the manager
     * @param sd_chip_select Pin to control the SD card on
     */
    SDManager(Manager *man, int sd_chip_select);

    /**
     * Initialize the SD card
     */
    bool begin();

    /** Hypnos installs a local RTC clock for all SdFat create/sync operations. Standalone
     * SDManager users retain explicit CSV dating from log(currentTime). */
    void setAutomaticFileTimestamps(bool enabled = true) { automaticFileTimestamps = enabled; }

    /**
     * Log the current sensor data to the SD card
     * @param currentTime The current time provided by the RTC this allows us to set accurate
     * modified/created times for files
     */
    bool log(DateTime currentTime);

    /** Independent outcomes. A false log() result can still mean the CSV row was saved. */
    SDLogResult getLastLogResult() const { return lastLogResult; }
    /** Retry only a rolled-back batch append for the same packaged sample; never writes CSV. */
    bool retryBatch();

    /** Optional additive-16 column and daily UTC verification. Changing the setting rotates
     * CSV via the existing schema check. The upload batch format is unchanged. */
    void setCsvChecksums(bool enabled = true) {
        if (csvChecksums != enabled) {
            csvChecksums = enabled;
            lastChecksumDay = 0;
        }
    }
    bool verifyCsvChecksums(const char *filename);

    /** Optional researcher-facing CSV without repeated name/instance columns (#314).
     * Set before the first log. A later change rotates CSV through header comparison.
     * Device identity stays in JSON/upload batches and the existing serial-number preamble. */
    void setCsvIdentityColumns(bool enabled = true) { csvIdentityColumns = enabled; }

    /** Select the RTC columns written to CSV. The JSON packet retains both timestamps. */
    void setCsvTimestampColumns(bool utc, bool local) {
        csvUtcTimestamp = utc;
        csvLocalTimestamp = local;
    }

    // Optionally select fields for CSV only. Use a deterministic function so header and row
    // selection agree. Device identity, RTC timestamps, checksums and upload packets are unchanged.
    using CsvFieldFilter = bool (*)(const char *module, const char *key);
    void setCsvFieldFilter(CsvFieldFilter filter) { csvFieldFilter = filter; }

    /**
     * Read the contents of a given file on the SD card and return them as a string
     *
     * The returned buffer is sized to the file and must be freed by the caller.
     * Files larger than the implementation safety limit return nullptr.
     *
     * @param fileName Name of the file to read from
     */
    char *readFile(const char *fileName);

    /*
     * Returns a reference to the opened file
     */
    File &getFile(const char *fileName) {
        myFile = sd.open(fileName);
        return myFile;
    };

    /**
     * Open an independent file handle. The default is read-only.
     *
     * Callers that retain a file while other Loom code may log to SD must use an independent
     * handle. The ordinary logger opens its own debug file and must not replace a retained batch
     * reader through SDManager::myFile.
     */
    File openFile(const char *fileName, oflag_t flags = O_RDONLY) { return sd.open(fileName, flags); }

    /**
     * Write a single line to a file
     * @param filename File to write to
     * @param content String to write to the line
     */
    bool writeLineToFile(const char *filename, const char *content);

    /** Stream one bounded diagnostic batch through the same checked append/rollback path.
     * The callback borrows the handle for this call only; it must not reenter SD or Logger. */
    bool writeDebugRecords(const char *filename, bool (*writer)(Print &, void *), void *context);

    /** Append Chrome events, restoring the previous JSON trailer if the append fails. */
    bool appendDebugTrace(const char *filename, bool (*writer)(Print &, void *), void *context);

    /** Append pretty JSON to the debug log without a document-sized RAM buffer. */
    bool writeJsonToFile(const char *filename, const DynamicJsonDocument &document);

    /** Debug logging is optional. Stop it for this boot after an uncertain SD append; keep
     * Serial diagnostics and the independent sample/batch storage paths available. */
    bool canWriteDebugLogs() const { return sdInitialized && !debugAppendBlocked; }
    SDWriteStatus getLastDebugWriteStatus() const { return lastDebugWriteStatus; }

    /**
     * Save a bounded reason before Hypnos requests an MCU reset. Separate from ordinary debug
     * logging; false means the intent could not be saved and the caller should stay awake.
     * Use Hypnos::requestReset() to save this marker and actually restart the board together.
     */
    bool prepareForReset(const char *reason);

    void setWriteDebug(bool enabled = true) { writeDebug = LOOM_COMPILE_SD_WRITE_DEBUG && enabled; }

    /**
     * Get the default SD card file name
     */
    const char *getDefaultFilename() { return this->fileName; };

    /**
     * Get the current batch file name
     */
    const char *getBatchFilename();

    /**
     * Has the SD card been initialized previously
     */
    bool hasSDInitialized() { return sdInitialized; };

    /**
     * Checks if a file exists
     * @param fileName The name of the file to check
     */
    bool fileExists(const char *fileName) { return sd.exists(fileName); };

    /**
     * Sets the batch size and thus enables batch logging
     */
    void setBatchSize(int size) { batch_size = size; };

    /**
     * Get the current batch index
     */
    int getCurrentBatch() { return hasRecoveredBatch() ? recoveryCount : current_batch; };
    bool hasRecoveredBatch() const { return recoveryFileName[0] != '\0'; }
    bool batchReady(bool includeNextSample = false) const {
        return sdInitialized && !batchClearPending && batch_size > 0 &&
               (hasRecoveredBatch() ||
                current_batch >= batch_size - (includeNextSample && !batchAppendBlocked ? 1 : 0));
    }

    /**
     * Clear the pending batch only after every record has been delivered.
     *
     * Keeping this operation separate from logBatch() makes the batch file transactional: a
     * temporary network failure cannot cause the next sample to truncate unsent records.
     */
    bool clearBatch();

    /**
     * Log to a different name other than one matching the device name
     */
    void setLogName(const char *name) {
        char requestedName[sizeof(overrideFileName)];
        strncpy(requestedName, name ? name : "", sizeof(requestedName) - 1);
        requestedName[sizeof(requestedName) - 1] = '\0';

        // Selecting a genuinely different base name should create a new session
        // file. Repeating the same setting must not rotate the file on wake.
        if (strcmp(overrideFileName, requestedName) != 0) {
            memcpy(overrideFileName, requestedName, sizeof(overrideFileName));
            logFileSelected = false;
            recoveryFileName[0] = '\0';
            recoveryScanPosition = 0;
            recoveryScanPending = true;
            batchClearPending = false;
            batchAppendBlocked = false;
            csvAppendBlocked = false;
        }
    };

    /** Current CSV number. Schema changes may rotate CSV while its upload batch stays put. */
    int getCurrentFileNumber() { return csvFileNumber; };
    // Diagnostic logs stay in this boot/session even if a genuine schema change rotates CSV.
    int getDebugFileNumber() const { return debugSessionNumber; }

    static constexpr size_t DEBUG_FILENAME_SIZE = loomDebugFiles::PATH_SIZE;
    /** Optional prefix for all diagnostic files; defaults to the Manager's device name.
     * Call before SD initialization. nullptr/empty restores the default. Names are copied
     * (max 63 characters), sanitized, and fixed for the session; CSV/batch names are separate. */
    bool setDebugLogName(const char *name) {
        char requested[loomDebugFiles::NAME_SIZE];
        if (!loomDebugFiles::copyName(requested, sizeof(requested), name)) return false;
        if (debugSessionNumber >= 0 && strcmp(debugLogName, requested) != 0) return false;
        memcpy(debugLogName, requested, strlen(requested) + 1);
        return true;
    }
    const char *getDebugLogName() const { return debugLogName[0] ? debugLogName : device_name; }
    bool getDebugFilePath(char *destination, size_t capacity, loomDebugFiles::Kind kind);

  private:
    static constexpr size_t LOG_BASENAME_SIZE = Manager::DEVICE_NAME_SIZE;
    static constexpr size_t LOG_FILENAME_SIZE = LOG_BASENAME_SIZE + 20;

    Manager *manInst; // Reference to the manager

    File myFile;       // File object used to handle reading and writing
    File scanningFile; // Used specifically to search through the directory
    File root;         // Open the root directory as a file

    SdFat sd; // SD Card Object

    int chip_select;                     // Chip select pin for the SD card
    char device_name[LOG_BASENAME_SIZE]; // Starting point of the SD file name
    static_assert(LOG_BASENAME_SIZE == loomDebugFiles::NAME_SIZE, "Diagnostic name capacity must match Manager");
    char debugLogName[loomDebugFiles::NAME_SIZE] = {}; // Empty uses the Manager/CSV default name.

    // A 63-character base + 10-digit counter + "-Batch.txt" + null needs at most 84 bytes.
    char batchFileName[LOG_FILENAME_SIZE];
    char fileName[LOG_FILENAME_SIZE];
    char overrideFileName[LOG_BASENAME_SIZE];
    char recoveryFileName[LOG_FILENAME_SIZE] = {};
    uint32_t recoveryScanPosition = 0;
    int recoveryCount = 0;
    bool recoveryScanPending = true;
    bool batchClearPending = false;  // Already acknowledged; retry clearing before further replay
    bool batchAppendBlocked = false; // An uncertain rollback must not corrupt the next record
    bool csvAppendBlocked = false;   // Preserve a possibly torn CSV; select a fresh file next time.
    SDLogResult lastLogResult;
    bool csvChecksums = false;
    bool csvIdentityColumns = true; // Keep existing CSV bytes unless the sketch opts out.
    bool csvUtcTimestamp = true;
    bool csvLocalTimestamp = true;
    CsvFieldFilter csvFieldFilter = nullptr;
    uint32_t lastChecksumDay = 0;
    uint32_t lastLogPacket = 0;

    int batch_size = -1;        // How many packets to log per batch
    int current_batch = 0;      // Current count of the batch
    int batchSessionNumber = 0; // Fixed for this session so recovery excludes its active batch.
    int csvFileNumber = 0;      // May advance independently after a CSV schema/write failure.

    bool sdInitialized = false;      // Whether the card is reachable for the current operation
    bool automaticFileTimestamps = false;
    bool logFileSelected = false;    // Whether this MCU boot session already chose its CSV filename
    int debugSessionNumber = -1;
    bool writeDebug = false;
    bool debugAppendBlocked = false; // An uncertain debug append needs inspection after this boot.
    SDWriteStatus lastDebugWriteStatus = SDWriteStatus::NotAttempted;
    SDWriteStatus bootResetStatus = SDWriteStatus::NotAttempted; // One record per boot, not wake
    bool resetIntentCleanupPending = false;

    SDWriteStatus logCsv(DateTime currentTime);
    SDWriteStatus logBatch(); // Append one JSON record to the current session's batch file
    bool findRecoveryBatch(); // Select another pre-boot batch without changing its bytes

    bool finishDebugWrite(File &file, uint32_t start, bool wroteAll);
    void recordBootReset(); // Best effort; a failed append is retried after SD recovery.

    // One emitter writes or compares the exact headers. No schema hash or large header buffer.
    bool writeHeaders(Print &output);
    bool selectNextCsvFile(); // Rotate CSV alone; pending batch records/counters keep their names.
    bool updateCurrentFileName(); // Update the current file name to log to based on files already
                                  // existing on the SD card
};
