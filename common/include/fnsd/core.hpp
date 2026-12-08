// FNS Doctor - core data model, knowledge base, diagnosis engine and storage
#pragma once

#include "fnsd/json.hpp"
#include "fnsd/util.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fnsd {

constexpr const char* kVersion = "1.0.0";

// ===========================================================================
// Reports
// ===========================================================================
enum class Source { Crash, Fatal, Erpt };
enum class Status { New, Analyzed, Resolved, Archived };

const char* sourceLabel(Source s);   // "CRASH", "FATAL", "ERPT"
const char* sourceFolder(Source s);  // "crash_reports" ...
const char* statusLabel(Status s);   // "Novo", ...
const char* statusKey(Status s);     // "new", ...
Status statusFromKey(const std::string& k);

struct Address {
    uint64_t addr = 0;
    bool valid = false;
    std::string module;     // module name when known ("nnSdk", "main", ...)
    uint64_t offset = 0;    // offset inside module
    std::string raw;        // raw textual representation
};

struct ModuleInfo {
    uint64_t start = 0;
    uint64_t end = 0;
    std::string name;
    std::string buildId;
};

struct KeyValue {
    std::string key;
    std::string value;
};

struct CrashReport {
    std::string path;          // full sdmc path
    std::string fileName;
    Source source = Source::Crash;
    bool archived = false;
    int64_t timestamp = 0;
    uint64_t fileSize = 0;

    bool parsedOk = false;
    std::string parseError;
    std::string formatVersion;

    bool hasResult = false;
    uint32_t result = 0;
    std::string errorCode;     // "2162-0002"

    bool hasProgramId = false;
    uint64_t programId = 0;
    std::string processName;
    bool isApplication = false;

    std::string exceptionType;     // "Data Abort", ...
    std::string exceptionDetail;   // fault address, opcode, break reason
    uint32_t fatalDesc = 0;        // fatal_errors (AFE) error_desc
    uint32_t esr = 0;
    uint64_t far = 0;

    Address pc, lr, sp, fp;
    std::vector<KeyValue> registers;
    std::vector<Address> stackTrace;
    std::vector<ModuleInfo> modules;
    std::string dyingMessage;
    std::string osVersion;           // from erpt, when present
    std::vector<KeyValue> fields;    // generic fields (erpt / unknown formats)
    int threadCount = 0;

    // Identity used for "same crash" grouping
    std::string signature() const;
    std::string key() const;          // stable id: "<folder>/<file>"
    std::vector<std::string> involvedModules() const; // pc, lr, stack (unique, in order)
};

uint32_t resultModule(uint32_t rc);
uint32_t resultDescription(uint32_t rc);
std::string errorCodeFromResult(uint32_t rc);
bool resultFromErrorCode(const std::string& code, uint32_t& rc);

bool parseReportFile(const std::string& path, Source src, CrashReport& out, std::string* rawOut = nullptr);
bool loadRawText(const CrashReport& r, std::string& out); // human readable raw (hex dump for binaries)

// ===========================================================================
// Knowledge base (error codes, modules, titles)
// ===========================================================================
enum class TitleKind {
    SystemModule,        // 0100000000000xxx (non-applet)
    SystemApplet,        // 0100000000001xxx
    AtmosphereComponent, // components replaced/implemented by Atmosphere
    HomebrewSysmodule,   // custom background service
    Overlay,             // nx-ovlloader / Tesla
    Application,         // games / apps
    Unknown
};

const char* titleKindLabel(TitleKind k);
TitleKind classifyTitle(uint64_t tid);
std::string builtinTitleName(uint64_t tid);
std::string titleName(uint64_t tid);              // signatures -> builtin -> NS (installed apps)
std::string titleDisplay(uint64_t tid, const std::string& processName = "");
bool isAtmosphereComponent(uint64_t tid);
bool isEssentialTitle(uint64_t tid);               // never offer to disable

const char* moduleName(uint32_t module);
struct ErrorInfo {
    std::string module;       // "Kernel", "FS", ...
    std::string name;         // short name
    std::string explanation;  // plain language
    bool known = false;
};
ErrorInfo describeResult(uint32_t rc);
std::string exceptionExplanation(const std::string& type);
const char* fatalDescName(uint32_t desc);
std::string esrDescription(uint32_t esr);

void knowledgeInitNs();   // enable installed-application name lookup (ns)
void knowledgeExitNs();

// ===========================================================================
// Environment (installed sysmodules, overlays, themes, versions)
// ===========================================================================
struct ContentEntry {
    uint64_t tid = 0;
    std::string path;
    std::string name;
    bool hasExefsNsp = false;   // sysmodule binary
    bool hasExefsDir = false;   // exefs patches / mods
    bool hasRomfs = false;
    bool hasCheats = false;
    bool boot2 = false;         // flags/boot2.flag (or legacy boot2.flag)
    bool disabledByUs = false;  // flags/boot2.flag.fnsd-off
    int64_t mtime = 0;
    bool isSysmodule() const { return hasExefsNsp; }
};

struct OverlayEntry {
    std::string path;
    std::string name;
    int64_t mtime = 0;
    uint64_t size = 0;
};

struct Environment {
    std::string hosVersion = "?";
    uint32_t hosPacked = 0;         // (maj<<16)|(min<<8)|mic
    std::string amsVersion = "?";
    uint32_t amsPacked = 0;
    uint32_t amsTargetFw = 0;       // packed like hosPacked
    std::string amsHash;
    bool amsKnown = false;
    bool emummc = false;
    std::vector<ContentEntry> contents;
    std::vector<OverlayEntry> overlays;
    bool themeInstalled = false;
    int64_t themeMtime = 0;
    std::vector<uint64_t> themeTids;

    const ContentEntry* findContent(uint64_t tid) const;
    std::vector<const ContentEntry*> activeSysmodules() const;
    const OverlayEntry* newestOverlay() const;
};

void queryVersions(Environment& env);
void scanEnvironment(Environment& env);
std::string packedVersionString(uint32_t packed);

// ===========================================================================
// Signatures (sdmc:/switch/FNS-Doctor/signatures.json)
// ===========================================================================
struct RuleAction {
    std::string type;    // disable_sysmodule, quarantine, quarantine_theme, quarantine_overlay, quarantine_mods, info
    std::string target;  // tid / path / placeholder
    std::string label;
};

struct Rule {
    std::string id;
    std::string title;
    std::string explanation;
    std::string severity;      // low, medium, high, critical
    int priority = 50;
    // match conditions (all present conditions must match)
    std::vector<uint64_t> programIds;
    std::vector<std::string> errorCodes;     // "2162-0002" (supports "2002-*")
    std::vector<std::string> exceptions;     // substring match
    std::vector<std::string> modulesAny;     // substring match on involved modules
    std::vector<std::string> textAny;        // substring match on raw text / fields
    std::vector<std::string> titleKinds;     // "application", "sysmodule", ...
    std::vector<std::string> sources;        // crash, fatal, erpt
    int minRepeat = 0;
    bool requiresTheme = false;
    bool requiresMods = false;
    std::vector<std::string> steps;
    std::vector<RuleAction> actions;
};

struct Signatures {
    bool loaded = false;
    int version = 0;
    std::string path;
    std::string error;
    std::map<uint64_t, std::string> titles;
    std::map<std::string, std::pair<std::string, std::string>> errors; // code -> (name, explanation)
    std::vector<Rule> rules;
};

Signatures& signatures();
bool loadSignatures(const std::string& path);
bool installDefaultSignatures(const std::string& romfsPath, bool overwrite);

// ===========================================================================
// Diagnosis
// ===========================================================================
enum class Target { HomeMenu, Sysmodule, Overlay, Game, Theme, SystemModule, Homebrew, Atmosphere, Unknown };
enum class Severity { Low, Medium, High, Critical };

const char* targetLabel(Target t);
const char* severityLabel(Severity s);

enum class ActionType {
    Info,
    DisableSysmodule,
    EnableSysmodule,
    QuarantinePath,
    QuarantineTheme,
    QuarantineOverlay,
};

struct Action {
    ActionType type = ActionType::Info;
    std::string label;       // short title
    std::string detail;      // explanation / what it does
    std::string target;      // path (for quarantine)
    uint64_t tid = 0;        // sysmodule tid
    int invasiveness = 1;    // 1 = only information ... 5 = very invasive
    bool needsReboot = false;
    bool executable() const { return type != ActionType::Info; }
};

struct Suspect {
    std::string module;          // module where it crashed (PC)
    std::string callerModule;    // first third-party module in the stack (if PC is system)
    bool pcIsThirdParty = false;
    std::string summary;
};

struct Diagnosis {
    Target target = Target::Unknown;
    std::string targetName;
    std::string headline;        // "O Menu HOME (qlaunch) travou"
    std::string cause;           // probable cause, one line
    std::string explanation;     // a few sentences in plain language
    int confidence = 0;          // 0-100
    Severity severity = Severity::Medium;
    ErrorInfo error;
    std::string exceptionText;
    Suspect suspect;
    std::vector<Action> actions;  // sorted: safest first
    std::vector<std::string> notes;
    std::vector<std::string> recentChanges;
    std::vector<std::string> matchedRules;
};

Diagnosis diagnose(const CrashReport& r, int repeatCount, const Environment& env);

// ===========================================================================
// Actions & quarantine
// ===========================================================================
struct ActionResult {
    bool ok = false;
    std::string message;
    bool needsReboot = false;
};

struct QuarantineItem {
    std::string id;
    std::string original;
    std::string stored;
    std::string reason;
    int64_t date = 0;
};

ActionResult executeAction(const Action& a);
ActionResult setSysmoduleBoot(uint64_t tid, bool enable);
ActionResult quarantinePath(const std::string& path, const std::string& reason);
std::vector<QuarantineItem> listQuarantine();
ActionResult restoreQuarantine(const std::string& id);
ActionResult deleteQuarantine(const std::string& id);
bool isSafeQuarantineTarget(const std::string& path);

// ===========================================================================
// Report store (scan, grouping, status persistence, cleanup)
// ===========================================================================
struct ReportGroup {
    std::vector<int> members;   // indices into ReportStore::entries (newest first)
    std::vector<int> events;    // primary entry of each distinct event (newest first)
    int primary = -1;           // newest primary entry
    int64_t first = 0;
    int64_t last = 0;
    int eventCount() const { return (int)events.size(); }
};

class ReportStore {
public:
    std::vector<CrashReport> entries;   // newest first
    std::vector<ReportGroup> groups;
    int maxPerFolder = 400;

    void scan(bool includeArchive = true);
    void buildGroups(bool collapseRepeats);
    void loadState();
    bool saveState() const;

    Status status(const CrashReport& r) const;
    Status groupStatus(const ReportGroup& g) const;
    void setStatus(const CrashReport& r, Status s);
    void setGroupStatus(const ReportGroup& g, Status s);

    bool archiveEntry(int idx);
    bool deleteEntry(int idx);
    int archiveResolved();
    int deleteOlderThan(int days);
    int purgeArchive();
    int countForProgram(uint64_t tid) const;

private:
    std::map<std::string, std::string> statusMap_;
};

// ===========================================================================
// Export
// ===========================================================================
std::string buildSupportSummary(const CrashReport& r, const Diagnosis& d, const Environment& env, int repeatCount);
bool exportSummary(const CrashReport& r, const Diagnosis& d, const Environment& env, int repeatCount, std::string& outPath);

struct CompareRow {
    std::string label;
    std::string a;
    std::string b;
    bool differs = false;
};
std::vector<CompareRow> compareReports(const CrashReport& a, const Diagnosis& da, const CrashReport& b, const Diagnosis& db);
void compareModules(const CrashReport& a, const CrashReport& b, std::vector<std::string>& onlyA, std::vector<std::string>& onlyB);

} // namespace fnsd
