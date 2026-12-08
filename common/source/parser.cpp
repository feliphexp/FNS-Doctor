// FNS Doctor - report parsers (creport text, AFE fatal binary, erpt msgpack)
#include "fnsd/core.hpp"

#include <cstring>

namespace fnsd {

// ---------------------------------------------------------------------------
// Labels
// ---------------------------------------------------------------------------
const char* sourceLabel(Source s) {
    switch (s) {
        case Source::Crash: return "CRASH";
        case Source::Fatal: return "FATAL";
        case Source::Erpt: return "ERPT";
    }
    return "?";
}

const char* sourceFolder(Source s) {
    switch (s) {
        case Source::Crash: return "crash_reports";
        case Source::Fatal: return "fatal_errors";
        case Source::Erpt: return "erpt_reports";
    }
    return "unknown";
}

const char* statusLabel(Status s) {
    switch (s) {
        case Status::New: return "Novo";
        case Status::Analyzed: return "Analisado";
        case Status::Resolved: return "Resolvido";
        case Status::Archived: return "Arquivado";
    }
    return "?";
}

const char* statusKey(Status s) {
    switch (s) {
        case Status::New: return "new";
        case Status::Analyzed: return "analyzed";
        case Status::Resolved: return "resolved";
        case Status::Archived: return "archived";
    }
    return "new";
}

Status statusFromKey(const std::string& k) {
    if (k == "analyzed") return Status::Analyzed;
    if (k == "resolved") return Status::Resolved;
    if (k == "archived") return Status::Archived;
    return Status::New;
}

// ---------------------------------------------------------------------------
// Result helpers
// ---------------------------------------------------------------------------
uint32_t resultModule(uint32_t rc) { return rc & 0x1FF; }
uint32_t resultDescription(uint32_t rc) { return (rc >> 9) & 0x1FFF; }

std::string errorCodeFromResult(uint32_t rc) {
    return strfmt("%04u-%04u", 2000 + resultModule(rc), resultDescription(rc));
}

bool resultFromErrorCode(const std::string& codeIn, uint32_t& rc) {
    std::string code = trim(codeIn);
    size_t dash = code.find('-');
    if (dash == std::string::npos || dash == 0) return false;
    int mod = atoi(code.substr(0, dash).c_str());
    int desc = atoi(code.substr(dash + 1).c_str());
    if (mod < 2000 || mod > 2511 || desc < 0 || desc > 0x1FFF) return false;
    rc = (uint32_t)(mod - 2000) | ((uint32_t)desc << 9);
    return true;
}

// ---------------------------------------------------------------------------
// CrashReport helpers
// ---------------------------------------------------------------------------
std::string CrashReport::key() const {
    return std::string(archived ? "archive/" : "") + sourceFolder(source) + "/" + fileName;
}

std::vector<std::string> CrashReport::involvedModules() const {
    std::vector<std::string> out;
    auto add = [&](const std::string& m) {
        if (m.empty()) return;
        for (const auto& e : out) if (e == m) return;
        out.push_back(m);
    };
    add(pc.module);
    add(lr.module);
    for (const auto& a : stackTrace) add(a.module);
    return out;
}

std::string CrashReport::signature() const {
    std::string sig = hasProgramId ? hex16(programId) : processName;
    sig += "|" + errorCode;
    sig += "|" + exceptionType;
    if (fatalDesc) sig += strfmt("|fd%X", fatalDesc);
    if (pc.valid) {
        if (!pc.module.empty()) sig += strfmt("|%s+%lX", pc.module.c_str(), (unsigned long)pc.offset);
    }
    return sig;
}

// ---------------------------------------------------------------------------
// Address parsing: "0000007100012345 (nnSdk + 0x12345)"
// ---------------------------------------------------------------------------
static Address parseAddress(const std::string& sIn) {
    Address a;
    std::string s = trim(sIn);
    a.raw = s;
    size_t i = 0;
    std::string hex;
    if (startsWith(s, "0x") || startsWith(s, "0X")) i = 2;
    while (i < s.size() && isxdigit((unsigned char)s[i]) && hex.size() < 16) hex += s[i++];
    uint64_t v = 0;
    if (!hex.empty() && parseHexU64(hex, v)) { a.addr = v; a.valid = true; }
    size_t lp = s.find('(');
    size_t rp = s.rfind(')');
    if (lp != std::string::npos && rp != std::string::npos && rp > lp) {
        std::string inner = s.substr(lp + 1, rp - lp - 1);
        size_t plus = inner.rfind('+');
        if (plus != std::string::npos) {
            a.module = trim(inner.substr(0, plus));
            uint64_t off = 0;
            if (parseHexU64(trim(inner.substr(plus + 1)), off)) a.offset = off;
        } else {
            a.module = trim(inner);
        }
    }
    return a;
}

// ---------------------------------------------------------------------------
// Atmosphere creport (text) parser
// ---------------------------------------------------------------------------
static bool splitKeyValue(const std::string& line, std::string& key, std::string& value) {
    size_t c = line.find(':');
    if (c == std::string::npos) return false;
    key = trim(line.substr(0, c));
    value = trim(line.substr(c + 1));
    return !key.empty();
}

static int indentOf(const std::string& line) {
    int n = 0;
    for (char ch : line) {
        if (ch == ' ') n++;
        else if (ch == '\t') n += 4;
        else break;
    }
    return n;
}

static bool parseYesNo(const std::string& v) {
    std::string l = toLower(trim(v));
    return l == "yes" || l == "true" || l == "1" || l == "sim";
}

static void parseCreportText(const std::string& text, CrashReport& r) {
    std::vector<std::string> lines = splitLines(text);
    std::string section;     // top-level section
    std::string sub;         // sub-section within crashed thread
    ModuleInfo* curModule = nullptr;
    bool sawSomething = false;

    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& raw = lines[li];
        std::string line = trim(raw);
        if (line.empty()) continue;
        int ind = indentOf(raw);

        if (li == 0 || (startsWith(line, "Atm") && icontains(line, "Report"))) {
            size_t v = line.find("(v");
            if (v != std::string::npos) {
                size_t e = line.find(')', v);
                if (e != std::string::npos) r.formatVersion = line.substr(v + 1, e - v - 1);
            }
            if (icontains(line, "Crash Report") || icontains(line, "Fatal Report")) sawSomething = true;
            if (li == 0) continue;
        }

        if (ind == 0) {
            std::string k, val;
            if (endsWith(line, ":")) {
                section = line.substr(0, line.size() - 1);
                sub.clear();
                curModule = nullptr;
                if (section == "Thread Report") {
                    // Count threads, but do not parse details
                    for (size_t j = li + 1; j < lines.size(); ++j)
                        if (startsWith(trim(lines[j]), "Thread ID:")) r.threadCount++;
                    break;
                }
                continue;
            }
            if (splitKeyValue(line, k, val)) {
                if (k == "Result") {
                    uint64_t rc = 0;
                    std::string hexPart = val;
                    size_t sp = hexPart.find(' ');
                    if (sp != std::string::npos) hexPart = hexPart.substr(0, sp);
                    if (parseHexU64(hexPart, rc)) {
                        r.result = (uint32_t)rc;
                        r.hasResult = true;
                        r.errorCode = errorCodeFromResult(r.result);
                    }
                    sawSomething = true;
                } else if (k == "Program ID" || k == "Title ID" || k == "Program Id") {
                    uint64_t tid = 0;
                    if (parseHexU64(val, tid)) { r.programId = tid; r.hasProgramId = true; }
                    sawSomething = true;
                } else if (k == "Process Name") {
                    r.processName = val;
                    sawSomething = true;
                } else if (k == "Firmware") {
                    r.osVersion = val;
                    r.fields.push_back({k, val});
                } else {
                    r.fields.push_back({k, val});
                }
            }
            continue;
        }

        // Indented lines
        std::string k, val;
        if (section == "Stack Trace") {
            if (splitKeyValue(line, k, val) && startsWith(k, "ReturnAddress")) {
                Address a = parseAddress(val);
                if (a.valid && a.addr != 0) r.stackTrace.push_back(a);
            }
            continue;
        }
        if (section == "General Purpose Registers") {
            if (splitKeyValue(line, k, val)) {
                Address a = parseAddress(val);
                r.registers.push_back({k, val});
                if (k == "PC") r.pc = a;
                else if (k == "LR") r.lr = a;
                else if (k == "SP") r.sp = a;
                else if (k == "FP") r.fp = a;
            }
            continue;
        }
        if (section == "Module Info") {
            if (startsWith(line, "Module") && endsWith(line, ":")) {
                r.modules.push_back(ModuleInfo{});
                curModule = &r.modules.back();
                continue;
            }
            if (curModule && splitKeyValue(line, k, val)) {
                if (k == "Address") {
                    size_t dash = val.find('-');
                    uint64_t a = 0, b = 0;
                    if (dash != std::string::npos) {
                        parseHexU64(val.substr(0, dash), a);
                        parseHexU64(val.substr(dash + 1), b);
                    }
                    curModule->start = a;
                    curModule->end = b;
                } else if (k == "Name") {
                    curModule->name = val;
                } else if (k == "Build Id" || k == "Build ID") {
                    curModule->buildId = val;
                }
            }
            continue;
        }

        if (section == "Crashed Thread Info") {
            if (endsWith(line, ":") && line.find(' ') == std::string::npos) {
                sub = line.substr(0, line.size() - 1);
                continue;
            }
            if (line == "Stack Trace:" || line == "Stack Dump:" || line == "Registers:") {
                sub = line.substr(0, line.size() - 1);
                continue;
            }
            if (!splitKeyValue(line, k, val)) continue;
            if (sub == "Registers" || (k.size() <= 6 && (startsWith(k, "X[") || k == "FP" || k == "LR" || k == "SP" || k == "PC"))) {
                Address a = parseAddress(val);
                r.registers.push_back({k, val});
                if (k == "PC") r.pc = a;
                else if (k == "LR") r.lr = a;
                else if (k == "SP") r.sp = a;
                else if (k == "FP") r.fp = a;
                continue;
            }
            if (sub == "Stack Trace" || startsWith(k, "ReturnAddress")) {
                r.stackTrace.push_back(parseAddress(val));
                continue;
            }
            if (k == "Thread Name") r.fields.push_back({"Thread", val});
            continue;
        }

        if (!splitKeyValue(line, k, val)) continue;

        if (section == "Process Info" || section == "Process Information") {
            if (k == "Process Name" || k == "Name") r.processName = val;
            else if (k == "Program ID" || k == "Title ID" || k == "Program Id") {
                uint64_t tid = 0;
                if (parseHexU64(val, tid)) { r.programId = tid; r.hasProgramId = true; }
            } else if (k == "Application") r.isApplication = parseYesNo(val);
            else r.fields.push_back({k, val});
            sawSomething = true;
        } else if (section == "Exception Info") {
            if (k == "Type") r.exceptionType = val;
            else if (k == "Address") r.fields.push_back({"Endereço da exceção", val});
            else {
                if (!r.exceptionDetail.empty()) r.exceptionDetail += "\n";
                r.exceptionDetail += k + ": " + val;
            }
        } else if (section == "Dying Message Info" || section == "Dying Message") {
            if (k == "Message" || k == "Dying Message") r.dyingMessage = val;
            else r.fields.push_back({k, val});
        } else {
            r.fields.push_back({k, val});
            // Generic text formats (e.g. fatal_reports) might carry the same keys
            if (k == "Program ID" || k == "Title ID") {
                uint64_t tid = 0;
                if (parseHexU64(val, tid)) { r.programId = tid; r.hasProgramId = true; }
            } else if (k == "PC") {
                r.pc = parseAddress(val);
            } else if (k == "LR") {
                r.lr = parseAddress(val);
            } else if (k == "Process Name") {
                r.processName = val;
            }
        }
    }

    // Fatal text reports use slightly different formats: be lenient
    if (!r.hasResult) {
        for (const auto& kv : r.fields) {
            if (kv.key == "Result" || kv.key == "Error Code" || kv.key == "Error Desc") {
                uint64_t rc = 0;
                std::string v = kv.value;
                size_t sp = v.find(' ');
                if (sp != std::string::npos) v = v.substr(0, sp);
                if (parseHexU64(v, rc)) {
                    r.result = (uint32_t)rc;
                    r.hasResult = true;
                    r.errorCode = errorCodeFromResult(r.result);
                }
            }
        }
    }

    // If module names in addresses are missing, resolve using the module list
    auto resolve = [&](Address& a) {
        if (!a.valid || !a.module.empty()) return;
        for (const auto& m : r.modules) {
            if (a.addr >= m.start && a.addr < m.end) {
                a.module = m.name.empty() ? strfmt("módulo@%lX", (unsigned long)m.start) : m.name;
                a.offset = a.addr - m.start;
                return;
            }
        }
    };
    resolve(r.pc);
    resolve(r.lr);
    for (auto& a : r.stackTrace) resolve(a);

    r.parsedOk = sawSomething || r.hasProgramId || r.hasResult;
    if (!r.parsedOk) r.parseError = "Formato de texto não reconhecido";
}

// ---------------------------------------------------------------------------
// fatal_errors/report_XXXXXXXX.bin (ams::impl::FatalErrorContext, "AFE2")
// ---------------------------------------------------------------------------
namespace {
template <typename T>
T rd(const std::string& b, size_t off) {
    T v{};
    if (off + sizeof(T) <= b.size()) memcpy(&v, b.data() + off, sizeof(T));
    return v;
}
}

static void parseFatalBinary(const std::string& data, CrashReport& r) {
    if (data.size() < 0x150 || data[0] != 'A' || data[1] != 'F' || data[2] != 'E') {
        r.parseError = "Arquivo binário sem assinatura AFE";
        return;
    }
    r.formatVersion = std::string("AFE") + data[3];
    r.fatalDesc = rd<uint32_t>(data, 0x4);
    r.programId = rd<uint64_t>(data, 0x8);
    r.hasProgramId = true;
    for (int i = 0; i < 29; ++i) {
        uint64_t v = rd<uint64_t>(data, 0x10 + i * 8);
        r.registers.push_back({strfmt("X[%02d]", i), hex16(v)});
    }
    uint64_t fp = rd<uint64_t>(data, 0x10 + 29 * 8);
    uint64_t lr = rd<uint64_t>(data, 0x10 + 30 * 8);
    uint64_t sp = rd<uint64_t>(data, 0x10 + 31 * 8);
    uint64_t pc = rd<uint64_t>(data, 0x110);
    uint64_t base = rd<uint64_t>(data, 0x118);
    uint32_t pstate = rd<uint32_t>(data, 0x120);
    uint32_t afsr0 = rd<uint32_t>(data, 0x124);
    uint32_t afsr1 = rd<uint32_t>(data, 0x128);
    r.esr = rd<uint32_t>(data, 0x12C);
    r.far = rd<uint64_t>(data, 0x130);
    uint64_t traceSize = rd<uint64_t>(data, 0x140);
    if (traceSize > 0x20) traceSize = 0x20;

    auto mk = [&](uint64_t v) {
        Address a;
        a.addr = v;
        a.valid = true;
        if (base && v >= base && v < base + 0x10000000ull) {
            a.module = "programa";
            a.offset = v - base;
            a.raw = strfmt("%016lX (programa + 0x%lX)", (unsigned long)v, (unsigned long)(v - base));
        } else {
            a.raw = hex16(v);
        }
        return a;
    };
    r.fp = mk(fp); r.lr = mk(lr); r.sp = mk(sp); r.pc = mk(pc);
    r.sp.module.clear(); r.fp.module.clear();
    r.registers.push_back({"FP", r.fp.raw});
    r.registers.push_back({"LR", r.lr.raw});
    r.registers.push_back({"SP", hex16(sp)});
    r.registers.push_back({"PC", r.pc.raw});
    r.registers.push_back({"PSTATE", strfmt("%08X", pstate)});
    r.registers.push_back({"AFSR0", strfmt("%08X", afsr0)});
    r.registers.push_back({"AFSR1", strfmt("%08X", afsr1)});
    r.registers.push_back({"ESR", strfmt("%08X", r.esr)});
    r.registers.push_back({"FAR", hex16(r.far)});
    r.registers.push_back({"Module base", hex16(base)});
    for (uint64_t i = 0; i < traceSize; ++i) {
        r.stackTrace.push_back(mk(rd<uint64_t>(data, 0x150 + i * 8)));
    }
    if (base) r.modules.push_back(ModuleInfo{base, 0, "programa", ""});
    r.exceptionType = fatalDescName(r.fatalDesc);
    r.exceptionDetail = esrDescription(r.esr);
    if (r.far) r.exceptionDetail += strfmt("\nEndereço da falha (FAR): %016lX", (unsigned long)r.far);
    r.parsedOk = true;
}

// ---------------------------------------------------------------------------
// erpt (msgpack) parser
// ---------------------------------------------------------------------------
namespace {
struct MsgPack {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;

    bool need(size_t n) {
        if ((size_t)(end - p) < n) { ok = false; return false; }
        return true;
    }
    uint64_t be(size_t n) {
        if (!need(n)) return 0;
        uint64_t v = 0;
        for (size_t i = 0; i < n; ++i) v = (v << 8) | p[i];
        p += n;
        return v;
    }
    std::string bytesToHex(size_t n) {
        if (!need(n)) return {};
        std::string out;
        size_t shown = n > 48 ? 48 : n;
        for (size_t i = 0; i < shown; ++i) out += strfmt("%02X", p[i]);
        if (shown < n) out += strfmt("... (%zu bytes)", n);
        p += n;
        return out;
    }
    std::string str(size_t n) {
        if (!need(n)) return {};
        std::string s((const char*)p, n);
        p += n;
        return s;
    }
    // Reads any value, returns its string representation
    std::string value(int depth = 0) {
        if (!need(1) || depth > 8) { ok = false; return {}; }
        uint8_t t = *p++;
        if (t <= 0x7f) return strfmt("%u", t);
        if (t >= 0xe0) return strfmt("%d", (int8_t)t);
        if ((t & 0xf0) == 0x80) return mapOrArray(t & 0x0f, true, depth);
        if ((t & 0xf0) == 0x90) return mapOrArray(t & 0x0f, false, depth);
        if ((t & 0xe0) == 0xa0) return str(t & 0x1f);
        switch (t) {
            case 0xc0: return "nil";
            case 0xc2: return "false";
            case 0xc3: return "true";
            case 0xc4: return bytesToHex((size_t)be(1));
            case 0xc5: return bytesToHex((size_t)be(2));
            case 0xc6: return bytesToHex((size_t)be(4));
            case 0xca: { uint32_t v = (uint32_t)be(4); float f; memcpy(&f, &v, 4); return strfmt("%g", f); }
            case 0xcb: { uint64_t v = be(8); double d; memcpy(&d, &v, 8); return strfmt("%g", d); }
            case 0xcc: return strfmt("%llu", (unsigned long long)be(1));
            case 0xcd: return strfmt("%llu", (unsigned long long)be(2));
            case 0xce: return strfmt("%llu", (unsigned long long)be(4));
            case 0xcf: return strfmt("%llu", (unsigned long long)be(8));
            case 0xd0: return strfmt("%d", (int8_t)be(1));
            case 0xd1: return strfmt("%d", (int16_t)be(2));
            case 0xd2: return strfmt("%d", (int32_t)be(4));
            case 0xd3: return strfmt("%lld", (long long)(int64_t)be(8));
            case 0xd9: return str((size_t)be(1));
            case 0xda: return str((size_t)be(2));
            case 0xdb: return str((size_t)be(4));
            case 0xdc: return mapOrArray((size_t)be(2), false, depth);
            case 0xdd: return mapOrArray((size_t)be(4), false, depth);
            case 0xde: return mapOrArray((size_t)be(2), true, depth);
            case 0xdf: return mapOrArray((size_t)be(4), true, depth);
            default: ok = false; return {};
        }
    }
    std::string mapOrArray(size_t n, bool isMap, int depth) {
        std::string out = isMap ? "{" : "[";
        for (size_t i = 0; i < n && ok; ++i) {
            if (i) out += ", ";
            if (out.size() > 300) { value(depth + 1); if (isMap) value(depth + 1); continue; }
            if (isMap) { out += value(depth + 1); out += ": "; }
            out += value(depth + 1);
        }
        if (out.size() > 300) out = out.substr(0, 300) + "...";
        out += isMap ? "}" : "]";
        return out;
    }
};
} // namespace

static bool looksLikeMsgPackMap(const std::string& d) {
    if (d.empty()) return false;
    uint8_t t = (uint8_t)d[0];
    return (t & 0xf0) == 0x80 || t == 0xde || t == 0xdf;
}

static void applyErptField(CrashReport& r, const std::string& k, const std::string& v) {
    if (k == "ErrorCode") {
        r.errorCode = v;
        uint32_t rc = 0;
        if (resultFromErrorCode(v, rc)) { r.result = rc; r.hasResult = true; }
    } else if (k == "ProgramId" || k == "ApplicationID" || k == "ApplicationId") {
        uint64_t tid = 0;
        if (parseHexU64(v, tid) && tid != 0 && (!r.hasProgramId || k == "ProgramId")) {
            r.programId = tid;
            r.hasProgramId = true;
        }
    } else if (k == "OsVersion" || k == "OSVersion") {
        r.osVersion = v;
    } else if (k == "ApplicationTitle") {
        if (r.processName.empty()) r.processName = v;
    } else if (k == "OccurrenceTimestamp" && r.timestamp == 0) {
        r.timestamp = atoll(v.c_str());
    } else if (k == "AbortFlag" && (v == "true" || v == "1")) {
        if (r.exceptionType.empty()) r.exceptionType = "Abort";
    } else if (k == "ErrorDescription" || k == "ErrorDescriptionString") {
        r.dyingMessage = v;
    }
}

static void parseErpt(const std::string& data, CrashReport& r) {
    if (looksLikeMsgPackMap(data)) {
        MsgPack mp{(const uint8_t*)data.data(), (const uint8_t*)data.data() + data.size()};
        uint8_t t = *mp.p++;
        size_t n = 0;
        if ((t & 0xf0) == 0x80) n = t & 0x0f;
        else if (t == 0xde) n = (size_t)mp.be(2);
        else n = (size_t)mp.be(4);
        for (size_t i = 0; i < n && mp.ok; ++i) {
            std::string k = mp.value();
            std::string v = mp.value();
            if (!mp.ok) break;
            r.fields.push_back({k, v});
            applyErptField(r, k, v);
        }
        r.formatVersion = "erpt/msgpack";
        r.parsedOk = !r.fields.empty();
        if (!r.parsedOk) r.parseError = "msgpack inválido";
        return;
    }
    // Plain text erpt: "Key: Value" per line
    for (const auto& line : splitLines(data)) {
        std::string k, v;
        if (splitKeyValue(line, k, v)) {
            r.fields.push_back({k, v});
            applyErptField(r, k, v);
        }
    }
    if (r.fields.empty()) parseCreportText(data, r);
    r.formatVersion = "erpt/texto";
    r.parsedOk = !r.fields.empty() || r.hasResult || r.hasProgramId;
    if (!r.parsedOk) r.parseError = "Formato de erpt não reconhecido";
}

// ---------------------------------------------------------------------------
// Filename metadata: "01692045123_0100000000001000.log"
// ---------------------------------------------------------------------------
static void parseFileNameMeta(CrashReport& r) {
    const std::string& n = r.fileName;
    size_t us = n.find('_');
    if (us != std::string::npos && us >= 9 && us <= 12) {
        bool digits = true;
        for (size_t i = 0; i < us; ++i) if (!isdigit((unsigned char)n[i])) { digits = false; break; }
        if (digits) {
            long long ts = atoll(n.substr(0, us).c_str());
            if (ts > 1000000000LL) r.timestamp = ts;
            std::string rest = n.substr(us + 1);
            size_t dot = rest.find('.');
            if (dot != std::string::npos) rest = rest.substr(0, dot);
            uint64_t tid = 0;
            if (rest.size() == 16 && parseHexU64(rest, tid)) {
                r.programId = tid;
                r.hasProgramId = true;
            }
        }
    }
}

bool parseReportFile(const std::string& path, Source src, CrashReport& r, std::string* rawOut) {
    r.path = path;
    r.fileName = baseName(path);
    r.source = src;
    parseFileNameMeta(r);
    int64_t fileTs = fileMTime(path);

    std::string data;
    if (!readFile(path, data, 256u * 1024u)) {
        r.parseError = "Não foi possível ler o arquivo";
        if (r.timestamp == 0) r.timestamp = fileTs;
        return false;
    }
    r.fileSize = data.size();

    if (src == Source::Fatal && data.size() >= 4 && data[0] == 'A' && data[1] == 'F' && data[2] == 'E') {
        parseFatalBinary(data, r);
    } else if (src == Source::Erpt) {
        parseErpt(data, r);
    } else {
        parseCreportText(data, r);
    }

    if (r.timestamp == 0) r.timestamp = fileTs;
    if (r.errorCode.empty() && r.hasResult) r.errorCode = errorCodeFromResult(r.result);
    if (rawOut) *rawOut = std::move(data);
    return r.parsedOk;
}

bool loadRawText(const CrashReport& r, std::string& out) {
    std::string data;
    if (!readFile(r.path, data, 256u * 1024u)) {
        out = "Não foi possível ler " + displayPath(r.path);
        return false;
    }
    bool binary = false;
    size_t probe = data.size() < 512 ? data.size() : 512;
    for (size_t i = 0; i < probe; ++i) {
        unsigned char c = (unsigned char)data[i];
        if (c == 0 || (c < 0x09)) { binary = true; break; }
    }
    if (r.source == Source::Erpt && looksLikeMsgPackMap(data)) binary = true;

    if (!binary) {
        out = std::move(data);
        return true;
    }

    out.clear();
    if (!r.fields.empty()) {
        out += "== Campos decodificados ==\n";
        for (const auto& kv : r.fields) out += kv.key + ": " + kv.value + "\n";
        out += "\n";
    }
    if (!r.registers.empty()) {
        out += "== Registradores ==\n";
        for (const auto& kv : r.registers) out += kv.key + ": " + kv.value + "\n";
        out += "\n";
    }
    out += "== Hex dump ==\n";
    size_t limit = data.size() < 0x2000 ? data.size() : 0x2000;
    for (size_t off = 0; off < limit; off += 16) {
        out += strfmt("%06zX  ", off);
        std::string ascii;
        for (size_t j = 0; j < 16; ++j) {
            if (off + j < limit) {
                unsigned char c = (unsigned char)data[off + j];
                out += strfmt("%02X ", c);
                ascii += (c >= 32 && c < 127) ? (char)c : '.';
            } else {
                out += "   ";
            }
        }
        out += " " + ascii + "\n";
    }
    if (limit < data.size()) out += strfmt("... (%zu bytes no total)\n", data.size());
    return true;
}

} // namespace fnsd
