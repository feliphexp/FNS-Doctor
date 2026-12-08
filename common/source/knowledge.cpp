// FNS Doctor - knowledge base: error codes, modules, title IDs
#include "fnsd/core.hpp"

#include <cstring>
#include <memory>

#ifdef __SWITCH__
#include <switch.h>
#endif

namespace fnsd {

// ---------------------------------------------------------------------------
// Title IDs
// ---------------------------------------------------------------------------
namespace {
struct TitleDef {
    uint64_t tid;
    const char* name;
};

const TitleDef kSystemTitles[] = {
    {0x0100000000000000, "fs (Sistema de arquivos)"},
    {0x0100000000000001, "ldr (Loader)"},
    {0x0100000000000002, "ncm (Gerenciador de conteúdo)"},
    {0x0100000000000003, "pm (Gerenciador de processos)"},
    {0x0100000000000004, "sm (Gerenciador de serviços)"},
    {0x0100000000000005, "boot"},
    {0x0100000000000006, "usb"},
    {0x0100000000000007, "htc/tma"},
    {0x0100000000000008, "boot2"},
    {0x0100000000000009, "settings"},
    {0x010000000000000A, "bus"},
    {0x010000000000000B, "bluetooth"},
    {0x010000000000000C, "bcat"},
    {0x010000000000000D, "dmnt (Debug monitor / cheats)"},
    {0x010000000000000E, "friends"},
    {0x010000000000000F, "nifm (Rede)"},
    {0x0100000000000010, "ptm (Energia/temperatura)"},
    {0x0100000000000012, "bsdsockets"},
    {0x0100000000000013, "hid (Controles)"},
    {0x0100000000000014, "audio"},
    {0x0100000000000015, "LogManager"},
    {0x0100000000000016, "wlan"},
    {0x0100000000000018, "ldn (Wireless local)"},
    {0x0100000000000019, "nvservices (GPU)"},
    {0x010000000000001A, "pcv (Clock/voltagem)"},
    {0x010000000000001B, "capmtp"},
    {0x010000000000001C, "nvnflinger"},
    {0x010000000000001D, "pcie"},
    {0x010000000000001E, "account"},
    {0x010000000000001F, "ns (Gerenciador de apps)"},
    {0x0100000000000020, "nfc"},
    {0x0100000000000021, "psc"},
    {0x0100000000000022, "capsrv (Captura)"},
    {0x0100000000000023, "am (Applet manager)"},
    {0x0100000000000024, "ssl"},
    {0x0100000000000025, "nim"},
    {0x0100000000000026, "cec"},
    {0x0100000000000027, "tspm"},
    {0x0100000000000028, "spl"},
    {0x0100000000000029, "lbl (Brilho)"},
    {0x010000000000002A, "btm"},
    {0x010000000000002B, "erpt (Error report)"},
    {0x010000000000002C, "time"},
    {0x010000000000002D, "vi (Display)"},
    {0x010000000000002E, "pctl (Controle parental)"},
    {0x010000000000002F, "npns"},
    {0x0100000000000030, "eupld"},
    {0x0100000000000031, "glue/arp"},
    {0x0100000000000032, "eclct"},
    {0x0100000000000033, "es (eTicket)"},
    {0x0100000000000034, "fatal"},
    {0x0100000000000035, "grc"},
    {0x0100000000000036, "creport (Crash report)"},
    {0x0100000000000037, "ro"},
    {0x0100000000000038, "profiler"},
    {0x0100000000000039, "sdb"},
    {0x010000000000003A, "migration"},
    {0x010000000000003B, "jit"},
    {0x010000000000003C, "jpegdec"},
    {0x010000000000003D, "safemode"},
    {0x010000000000003E, "olsc"},
    {0x010000000000003F, "dt"},
    {0x0100000000000040, "nd"},
    {0x0100000000000041, "ngct"},
    {0x0100000000000042, "pgl"},
    {0x0100000000000045, "omm"},
    {0x0100000000000046, "eth"},
    {0x0100000000000050, "ngc"},
    // Applets
    {0x0100000000001000, "Menu HOME (qlaunch)"},
    {0x0100000000001001, "auth"},
    {0x0100000000001002, "cabinet (amiibo)"},
    {0x0100000000001003, "controller (Applet de controles)"},
    {0x0100000000001004, "dataErase"},
    {0x0100000000001005, "error (Applet de erro)"},
    {0x0100000000001006, "netConnect"},
    {0x0100000000001007, "playerSelect (Seleção de usuário)"},
    {0x0100000000001008, "swkbd (Teclado)"},
    {0x0100000000001009, "miiEdit"},
    {0x010000000000100A, "web (Navegador)"},
    {0x010000000000100B, "shop (eShop applet)"},
    {0x010000000000100C, "overlayDisp (Overlay do sistema)"},
    {0x010000000000100D, "Álbum (photoViewer / hbmenu)"},
    {0x010000000000100E, "set"},
    {0x010000000000100F, "offlineWeb"},
    {0x0100000000001010, "loginShare"},
    {0x0100000000001011, "wifiWebAuth"},
    {0x0100000000001012, "starter"},
    {0x0100000000001013, "myPage (Página de usuário)"},
    {0x0100000000001015, "maintenance"},
    {0x010000000000101C, "gameCard"},
    // Atmosphere
    {0x010041544D530000, "ams_mitm (Atmosphère)"},
    // Popular homebrew sysmodules / overlays
    {0x420000000007E51A, "nx-ovlloader (Tesla)"},
    {0x00FF0000636C6BFF, "sys-clk"},
    {0x010000000000BD00, "MissionControl"},
    {0x4200000000000010, "ldn_mitm"},
    {0x0100000000000352, "emuiibo"},
    {0x690000000000000D, "sys-con"},
    {0x0000000000534C56, "SaltyNX"},
    {0x420000000000000E, "sys-ftpd"},
    {0x0100000000000F12, "Fizeau"},
    {0x430000000000000B, "sys-botbase"},
    {0x420000000000000B, "sys-patch"},
    {0x00FF0000A53BB665, "SysDVR"},
    {0x4200000000000000, "sys-tune"},
    {0x0100000000000081, "nxdumptool sysmodule"},
    {0x0100000000000BEF, "nxsh"},
    {0x0100000000006480, "sys-screenuploader"},
    {0x0100000000000FAF, "Disable Quest"},
    {0x0100000000000901, "sys-ftpd (alt)"},
    {0x0100000000000BED, "QuickNTP sysmodule"},
};

const uint64_t kAtmosphereTids[] = {
    0x0100000000000000, // fs (via ams patches)
    0x0100000000000001, 0x0100000000000002, 0x0100000000000003, 0x0100000000000004,
    0x0100000000000005, 0x0100000000000008, 0x010000000000000D, 0x0100000000000015,
    0x0100000000000028, 0x010000000000002B, 0x0100000000000034, 0x0100000000000036,
    0x0100000000000037, 0x010000000000003C, 0x0100000000000042, 0x010041544D530000,
};

const uint64_t kEssentialTids[] = {
    0x0100000000000000, 0x0100000000000001, 0x0100000000000002, 0x0100000000000003,
    0x0100000000000004, 0x0100000000000005, 0x0100000000000008, 0x0100000000000028,
    0x0100000000000034, 0x0100000000000036, 0x0100000000001000, 0x010041544D530000,
};

bool g_nsReady = false;
std::map<uint64_t, std::string> g_nsCache;

std::string nsTitleName(uint64_t tid) {
#ifdef __SWITCH__
    if (!g_nsReady) return {};
    auto it = g_nsCache.find(tid);
    if (it != g_nsCache.end()) return it->second;
    std::string name;
    std::unique_ptr<NsApplicationControlData> data(new NsApplicationControlData());
    u64 actual = 0;
    Result rc = nsGetApplicationControlData(NsApplicationControlSource_Storage, tid, data.get(), sizeof(NsApplicationControlData), &actual);
    if (R_SUCCEEDED(rc) && actual >= sizeof(NacpStruct)) {
        NacpLanguageEntry* le = nullptr;
        if (R_SUCCEEDED(nacpGetLanguageEntry(&data->nacp, &le)) && le) name = le->name;
        if (name.empty()) {
            for (int i = 0; i < 16; ++i) {
                if (data->nacp.lang[i].name[0]) { name = data->nacp.lang[i].name; break; }
            }
        }
    }
    g_nsCache[tid] = name;
    return name;
#else
    (void)tid;
    return {};
#endif
}
} // namespace

void knowledgeInitNs() {
#ifdef __SWITCH__
    if (!g_nsReady && R_SUCCEEDED(nsInitialize())) g_nsReady = true;
#endif
}

void knowledgeExitNs() {
#ifdef __SWITCH__
    if (g_nsReady) { nsExit(); g_nsReady = false; }
#endif
}

const char* titleKindLabel(TitleKind k) {
    switch (k) {
        case TitleKind::SystemModule: return "Módulo do sistema";
        case TitleKind::SystemApplet: return "Applet do sistema";
        case TitleKind::AtmosphereComponent: return "Componente do Atmosphère";
        case TitleKind::HomebrewSysmodule: return "Sysmodule homebrew";
        case TitleKind::Overlay: return "Overlay (Tesla)";
        case TitleKind::Application: return "Jogo / aplicativo";
        case TitleKind::Unknown: return "Desconhecido";
    }
    return "?";
}

bool isAtmosphereComponent(uint64_t tid) {
    for (uint64_t t : kAtmosphereTids) if (t == tid) return true;
    return false;
}

bool isEssentialTitle(uint64_t tid) {
    for (uint64_t t : kEssentialTids) if (t == tid) return true;
    return false;
}

std::string builtinTitleName(uint64_t tid) {
    for (const auto& t : kSystemTitles) if (t.tid == tid) return t.name;
    return {};
}

TitleKind classifyTitle(uint64_t tid) {
    if (tid == 0x420000000007E51A) return TitleKind::Overlay;
    if (tid == 0x010041544D530000) return TitleKind::AtmosphereComponent;
    if ((tid >> 32) == 0x01000000) {
        // Known homebrew sysmodules that live in the system range
        if (tid == 0x010000000000BD00 || tid == 0x0100000000000352 || tid == 0x0100000000000F12 ||
            tid == 0x0100000000000081 || tid == 0x0100000000000BEF || tid == 0x0100000000006480 ||
            tid == 0x0100000000000FAF || tid == 0x0100000000000901 || tid == 0x0100000000000BED)
            return TitleKind::HomebrewSysmodule;
        if (tid >= 0x0100000000001000 && tid <= 0x01000000000010FF) return TitleKind::SystemApplet;
        if (tid < 0x0100000000001000) {
            if (isAtmosphereComponent(tid)) return TitleKind::AtmosphereComponent;
            return builtinTitleName(tid).empty() ? TitleKind::HomebrewSysmodule : TitleKind::SystemModule;
        }
        return TitleKind::HomebrewSysmodule;
    }
    if ((tid >> 56) == 0x01 && tid >= 0x0100000100000000ull) return TitleKind::Application;
    if (tid == 0) return TitleKind::Unknown;
    return TitleKind::HomebrewSysmodule;
}

std::string titleName(uint64_t tid) {
    auto& sig = signatures();
    auto it = sig.titles.find(tid);
    if (it != sig.titles.end()) return it->second;
    std::string b = builtinTitleName(tid);
    if (!b.empty()) return b;
    if (classifyTitle(tid) == TitleKind::Application) {
        // Updates (...800) and base share the name
        std::string n = nsTitleName(tid & ~0xFFFull);
        if (!n.empty()) return n;
    }
    return {};
}

std::string titleDisplay(uint64_t tid, const std::string& processName) {
    std::string n = titleName(tid);
    if (!n.empty()) return n;
    if (!processName.empty()) return processName;
    if (tid == 0) return "Desconhecido";
    return hex16(tid);
}

// ---------------------------------------------------------------------------
// Result modules
// ---------------------------------------------------------------------------
const char* moduleName(uint32_t m) {
    switch (m) {
        case 1: return "Kernel";
        case 2: return "FS";
        case 3: return "OS";
        case 4: return "HTCS";
        case 5: return "NCM";
        case 6: return "DD";
        case 8: return "LR";
        case 9: return "Loader";
        case 10: return "CMIF/SF";
        case 11: return "HIPC";
        case 12: return "TMA";
        case 13: return "DMNT";
        case 14: return "GDS";
        case 15: return "PM";
        case 16: return "NS";
        case 17: return "BSD Sockets";
        case 18: return "HTC";
        case 20: return "NCM Content";
        case 21: return "SM";
        case 22: return "RO";
        case 23: return "GC";
        case 24: return "SDMMC";
        case 25: return "OVLN";
        case 26: return "SPL";
        case 27: return "Socket";
        case 30: return "DDSF";
        case 32: return "Async";
        case 33: return "Util";
        case 35: return "TIPC";
        case 100: return "ETHC";
        case 101: return "I2C";
        case 102: return "GPIO";
        case 103: return "UART";
        case 105: return "Settings";
        case 107: return "WLAN";
        case 108: return "XCD";
        case 110: return "NIFM";
        case 111: return "HwOpus";
        case 113: return "Bluetooth";
        case 114: return "VI";
        case 115: return "NFP";
        case 116: return "Time";
        case 117: return "FGM";
        case 118: return "OE";
        case 120: return "PCIe";
        case 121: return "Friends";
        case 122: return "BCAT";
        case 123: return "SSL";
        case 124: return "Account";
        case 125: return "News";
        case 126: return "Mii";
        case 127: return "NFC";
        case 128: return "AM";
        case 129: return "Play Report";
        case 130: return "AHID";
        case 132: return "Home Menu (qlaunch)";
        case 133: return "PCV";
        case 134: return "USB PD";
        case 135: return "BPC";
        case 136: return "PSM";
        case 137: return "NIM";
        case 138: return "PSC";
        case 139: return "TC";
        case 140: return "USB";
        case 141: return "NSD";
        case 142: return "PCTL";
        case 143: return "BTM";
        case 144: return "LA";
        case 145: return "eTicket";
        case 146: return "NGC";
        case 147: return "ERPT";
        case 148: return "APM";
        case 149: return "CEC";
        case 150: return "Profiler";
        case 151: return "ECS License";
        case 153: return "Audio";
        case 154: return "LBL";
        case 162: return "Aplicação (crash)";
        case 168: return "Userland (crash/abort)";
        case 198: return "Capture/Album";
        case 202: return "HID";
        case 203: return "LDN";
        case 205: return "IRSensor";
        case 206: return "Capture";
        case 208: return "Manu";
        case 211: return "ATK";
        case 212: return "Web";
        case 218: return "GRC";
        case 222: return "Migration";
        case 345: return "libnx";
        case 346: return "Homebrew ABI";
        case 347: return "Homebrew Loader";
        case 348: return "libnx (NVIDIA)";
        case 349: return "libnx (Binder)";
        case 420: return "Atmosphère";
        case 428: return "Sysmodule homebrew (custom)";
    }
    return nullptr;
}

namespace {
struct ErrDef {
    uint32_t module;
    uint32_t desc;   // 0xFFFF = any description for this module
    const char* name;
    const char* explanation;
};

const ErrDef kErrors[] = {
    // Kernel
    {1, 7, "OutOfSessions", "O sistema ficou sem sessões de serviço disponíveis. Muitos sysmodules/overlays abertos ao mesmo tempo costumam causar isso."},
    {1, 14, "InvalidArgument", "Uma chamada ao kernel recebeu um argumento inválido (bug no programa ou binário incompatível)."},
    {1, 59, "TerminationRequested", "O processo foi encerrado a pedido do sistema."},
    {1, 101, "InvalidSize", "Tamanho de memória inválido numa chamada ao kernel."},
    {1, 102, "InvalidAddress", "Endereço de memória inválido numa chamada ao kernel."},
    {1, 103, "OutOfResource", "Os recursos do kernel se esgotaram. Muito comum quando há sysmodules demais rodando."},
    {1, 104, "OutOfMemory", "Falta de memória. O sistema ou o processo ficou sem RAM disponível."},
    {1, 105, "OutOfHandles", "O processo ficou sem handles. Geralmente vazamento de recursos num sysmodule/overlay."},
    {1, 106, "InvalidCurrentMemory", "Estado de memória inválido (memória já liberada ou mapeada de forma incorreta)."},
    {1, 108, "InvalidNewMemoryPermission", "Permissão de memória inválida solicitada (código/patch incompatível)."},
    {1, 114, "InvalidHandle", "Handle inválido usado pelo programa (bug ou serviço encerrado)."},
    {1, 115, "InvalidPointer", "Ponteiro inválido passado ao kernel."},
    {1, 117, "TimedOut", "Tempo limite esgotado aguardando o sistema."},
    {1, 118, "Cancelled", "Operação cancelada."},
    {1, 119, "OutOfRange", "Valor fora do intervalo permitido."},
    {1, 121, "NotFound", "Recurso do kernel não encontrado."},
    {1, 123, "SessionClosed", "A sessão com um serviço foi fechada (o serviço do outro lado travou ou reiniciou)."},
    {1, 125, "InvalidState", "Operação em estado inválido."},
    {1, 127, "NotSupported", "Operação não suportada nesta versão do sistema (binário feito para outro firmware?)."},
    {1, 131, "PortClosed", "Porta de serviço fechada: o serviço de destino não está mais rodando."},
    {1, 132, "LimitReached", "Limite de recursos atingido (memória/threads/sessões). Reduza sysmodules ativos."},
    {1, 259, "OutOfAddressSpace", "Sem espaço de endereçamento disponível para o processo."},
    {1, 260, "MessageTooLarge", "Mensagem IPC grande demais."},
    {1, 520, "ProcessTerminated", "O processo foi finalizado."},
    // FS
    {2, 1, "PathNotFound", "Um arquivo ou pasta esperado não foi encontrado no cartão SD/NAND."},
    {2, 2, "PathAlreadyExists", "O arquivo/pasta já existe."},
    {2, 7, "TargetLocked", "O arquivo está em uso/travado por outro processo."},
    {2, 30, "NotEnoughFreeSpace", "Espaço livre insuficiente."},
    // NCM / LR
    {5, 1, "InvalidContentStorageBase", "Armazenamento de conteúdo inválido."},
    {5, 5, "ContentNotFound", "Conteúdo não encontrado. Jogo/atualização ausente ou instalação incompleta."},
    {5, 7, "PlaceHolderNotFound", "Placeholder de instalação não encontrado."},
    {8, 2, "ProgramNotFound", "Programa não encontrado. Pode ser um jogo/atualização ausente ou um sysmodule apontando para conteúdo inexistente."},
    {8, 3, "DataNotFound", "Dados do sistema não encontrados."},
    // Loader
    {9, 1, "TooLongArgument", "Argumento de inicialização longo demais."},
    {9, 2, "TooManyArguments", "Muitos argumentos de inicialização."},
    {9, 3, "TooLargeMeta", "NPDM grande demais."},
    {9, 4, "InvalidMeta", "NPDM (main.npdm) inválido. Sysmodule/exefs corrompido ou feito para outra versão."},
    {9, 5, "InvalidNso", "Binário NSO inválido. exefs/patch corrompido."},
    {9, 6, "InvalidPath", "Caminho inválido no loader."},
    {9, 7, "TooManyProcesses", "Processos demais em execução."},
    {9, 8, "NotPinned", "Programa não fixado."},
    {9, 9, "InvalidProgramId", "Program ID inválido."},
    {9, 10, "InvalidVersion", "Versão inválida: o conteúdo exige um firmware diferente."},
    {9, 11, "InvalidAcidSignature", "Assinatura ACID inválida. Normalmente faltam sigpatches/patches de assinatura atualizados (ou use sys-patch)."},
    {9, 12, "InvalidNcaSignature", "Assinatura de NCA inválida. Faltam sigpatches compatíveis com o firmware atual."},
    {9, 51, "InsufficientAddressSpace", "Sem espaço de endereçamento para carregar o programa."},
    {9, 52, "InvalidNro", "NRO inválido."},
    {9, 53, "InvalidNrr", "NRR inválido."},
    {9, 54, "InvalidSignature", "Assinatura inválida."},
    {9, 55, "InsufficientNroRegistrations", "Registros de NRO insuficientes."},
    {9, 56, "InsufficientNrrRegistrations", "Registros de NRR insuficientes."},
    // SF/HIPC
    {10, 0xFFFF, "Erro de IPC (CMIF)", "Falha na comunicação com um serviço do sistema. Geralmente o serviço travou ou a interface mudou após update de firmware."},
    {11, 0xFFFF, "Erro de IPC (HIPC)", "Falha na comunicação entre processos. Pode indicar sysmodule/mitm incompatível."},
    // PM
    {15, 1, "ProcessNotFound", "Processo não encontrado."},
    {15, 2, "AlreadyStarted", "Processo já iniciado."},
    {15, 3, "NotTerminated", "Processo não finalizado."},
    {15, 4, "DebugHookInUse", "Debug hook em uso."},
    {15, 5, "ApplicationRunning", "Já existe uma aplicação em execução."},
    {15, 6, "InvalidSize", "Tamanho inválido."},
    // SM
    {21, 1, "OutOfProcesses", "O gerenciador de serviços ficou sem slots de processo."},
    {21, 2, "InvalidClient", "Cliente inválido no gerenciador de serviços."},
    {21, 3, "OutOfSessions", "Sem sessões disponíveis no gerenciador de serviços (sysmodules demais)."},
    {21, 4, "AlreadyRegistered", "Serviço já registrado: dois sysmodules tentando registrar o mesmo serviço (conflito)."},
    {21, 5, "OutOfServices", "Limite de serviços registrados atingido (sysmodules demais)."},
    {21, 6, "InvalidServiceName", "Nome de serviço inválido."},
    {21, 7, "NotRegistered", "Serviço não registrado: o programa depende de um sysmodule que não está rodando."},
    {21, 8, "NotAllowed", "Acesso ao serviço negado (permissões do NPDM)."},
    {21, 9, "TooLargeAccessControl", "Controle de acesso grande demais."},
    // RO
    {22, 0xFFFF, "Erro do RO (NRO/NRR)", "Falha ao carregar módulos dinâmicos (plugins/NROs)."},
    // SDMMC
    {24, 0xFFFF, "Erro de SDMMC", "Erro de leitura/escrita no armazenamento (cartão SD ou eMMC). Teste/forme o cartão SD."},
    // SPL
    {26, 0xFFFF, "Erro de SPL", "Falha em operação criptográfica/segura."},
    // Settings
    {105, 0xFFFF, "Erro de Settings", "Falha ao ler/gravar configurações do sistema."},
    // Applications
    {162, 2, "Crash da aplicação", "O programa sofreu uma exceção (acesso inválido à memória ou abort). Comum com mods, cheats ou versão incompatível."},
    {162, 0xFFFF, "Crash da aplicação", "A aplicação foi encerrada após uma falha interna."},
    {168, 2, "Crash de userland", "O processo abortou por um acesso inválido à memória (segfault)."},
    {168, 0xFFFF, "Abort de userland", "O processo abortou intencionalmente após uma verificação falhar."},
    // libnx / hbloader
    {345, 0xFFFF, "Erro do libnx", "Erro interno de um homebrew construído com libnx (serviço indisponível, heap, etc.)."},
    {346, 0xFFFF, "Erro de ABI homebrew", "Falha no ambiente homebrew."},
    {347, 0xFFFF, "Erro do hbloader", "Falha do homebrew loader. Verifique hbmenu.nro / hbl e a versão do Atmosphère."},
    // Atmosphere
    {420, 1, "ExosphereNotPresent", "Exosphère não está presente: o sistema não foi iniciado pelo Atmosphère corretamente."},
    {420, 2, "VersionMismatch", "Incompatibilidade de versão entre componentes do Atmosphère ou com um sysmodule."},
    {420, 0xFFFF, "Erro do Atmosphère", "Erro interno do Atmosphère. Atualize o Atmosphère para a versão mais recente."},
};
} // namespace

ErrorInfo describeResult(uint32_t rc) {
    ErrorInfo info;
    uint32_t mod = resultModule(rc);
    uint32_t desc = resultDescription(rc);
    const char* mn = moduleName(mod);
    info.module = mn ? mn : strfmt("Módulo %u", mod);

    std::string code = errorCodeFromResult(rc);
    auto& sig = signatures();
    auto sit = sig.errors.find(code);
    if (sit != sig.errors.end()) {
        info.name = sit->second.first;
        info.explanation = sit->second.second;
        info.known = true;
        return info;
    }
    if (mod == 2) {
        struct Range { uint32_t lo, hi; const char* name; const char* expl; };
        static const Range kFsRanges[] = {
            {2000, 2499, "SdCardAccessFailed", "Falha ao acessar o cartão SD. O cartão pode estar corrompido, mal encaixado ou com problema no sistema de arquivos (FAT32/exFAT)."},
            {2500, 2999, "GameCardAccessFailed", "Falha ao acessar o cartucho de jogo."},
            {3200, 3499, "AllocationFailure", "O FS não conseguiu alocar memória (sistema sem RAM; sysmodules demais?)."},
            {3000, 3999, "Erro interno do FS", "Erro interno do sistema de arquivos."},
            {4001, 4299, "RomCorrupted", "RomFS corrompido: mods de romfs incompatíveis ou dump/instalação corrompida."},
            {4301, 4499, "SaveDataCorrupted", "Save data corrompido."},
            {4501, 4599, "NcaCorrupted", "Conteúdo (NCA) corrompido ou modificado. Verifique o jogo/atualização instalados."},
            {4000, 4999, "DataCorrupted", "Dados corrompidos detectados (sistema de arquivos ou conteúdo instalado)."},
            {5000, 5999, "Unexpected", "Estado inesperado no sistema de arquivos."},
            {6000, 6999, "PreconditionViolation", "Operação de arquivo inválida (caminho, argumento ou permissão). Normalmente bug do programa."},
        };
        for (const auto& rg : kFsRanges) {
            if (desc >= rg.lo && desc <= rg.hi) {
                info.name = rg.name;
                info.explanation = rg.expl;
                info.known = true;
                for (const auto& e : kErrors) {
                    if (e.module == 2 && e.desc == desc) { info.name = e.name; info.explanation = e.explanation; }
                }
                return info;
            }
        }
    }
    const ErrDef* wildcard = nullptr;
    for (const auto& e : kErrors) {
        if (e.module != mod) continue;
        if (e.desc == desc) {
            info.name = e.name;
            info.explanation = e.explanation;
            info.known = true;
            return info;
        }
        if (e.desc == 0xFFFF) wildcard = &e;
    }
    if (wildcard) {
        info.name = wildcard->name;
        info.explanation = wildcard->explanation;
        info.known = true;
        return info;
    }
    if (rc == 0) {
        info.name = "Sem código de resultado";
        info.explanation = "O relatório não traz um código de erro (comum em exceções de CPU como Data Abort).";
        return info;
    }
    info.name = strfmt("Descrição %u", desc);
    info.explanation = "Código não catalogado. Você pode adicioná-lo em signatures.json.";
    return info;
}

std::string exceptionExplanation(const std::string& t) {
    if (t.empty()) return {};
    if (icontains(t, "Instruction Abort"))
        return "Tentou executar código num endereço inválido. Indica ponteiro de função corrompido, módulo descarregado ou patch de código (exefs/IPS/cheat) incorreto.";
    if (icontains(t, "Data Abort"))
        return "Acessou memória inválida (ponteiro nulo ou corrompido). Causa mais comum de crash; frequentemente ligada a mods, cheats ou versões incompatíveis.";
    if (icontains(t, "Undefined Instruction"))
        return "Encontrou uma instrução de CPU inválida. Normalmente um patch de código mal aplicado ou binário corrompido.";
    if (icontains(t, "Alignment") || icontains(t, "Misalign"))
        return "Acesso desalinhado à memória (PC/SP). Indica pilha ou ponteiro corrompido.";
    if (icontains(t, "User Break") || icontains(t, "Abort") || icontains(t, "std::abort"))
        return "O programa abortou de propósito porque uma verificação interna falhou (por exemplo, um serviço retornou um erro inesperado). O código de resultado indica o motivo.";
    if (icontains(t, "Undefined System Call") || icontains(t, "Bad SVC"))
        return "Chamada de sistema não permitida ou inexistente. Binário feito para outra versão de firmware ou com permissões (NPDM) erradas.";
    if (icontains(t, "System Memory Error"))
        return "Erro de memória do sistema.";
    if (icontains(t, "Breakpoint") || icontains(t, "Debugger"))
        return "Parada por breakpoint/debugger.";
    if (icontains(t, "SError"))
        return "Erro assíncrono de hardware/barramento (SError). Pode indicar overclock instável ou hardware.";
    return "Exceção de CPU do tipo " + t + ".";
}

const char* fatalDescName(uint32_t d) {
    switch (d) {
        case 0x100: return "Instruction Abort";
        case 0x101: return "Data Abort";
        case 0x102: return "PC Misalignment";
        case 0x103: return "SP Misalignment";
        case 0x104: return "Trap";
        case 0x106: return "SError";
        case 0x301: return "Bad SVC";
        case 0xFFE: return "std::abort()";
        default: return "Exceção desconhecida";
    }
}

std::string esrDescription(uint32_t esr) {
    uint32_t ec = esr >> 26;
    const char* what = "Desconhecido";
    switch (ec) {
        case 0x00: what = "Motivo desconhecido"; break;
        case 0x01: what = "WFI/WFE"; break;
        case 0x0E: what = "Estado de execução ilegal"; break;
        case 0x15: what = "SVC (chamada de sistema)"; break;
        case 0x18: what = "Instrução de sistema (MSR/MRS) proibida"; break;
        case 0x20: what = "Instruction Abort (nível inferior)"; break;
        case 0x21: what = "Instruction Abort (mesmo nível)"; break;
        case 0x22: what = "PC desalinhado"; break;
        case 0x24: what = "Data Abort (nível inferior)"; break;
        case 0x25: what = "Data Abort (mesmo nível)"; break;
        case 0x26: what = "SP desalinhado"; break;
        case 0x2C: what = "Exceção de ponto flutuante"; break;
        case 0x2F: what = "SError"; break;
        case 0x3C: what = "BRK (breakpoint/abort)"; break;
    }
    return strfmt("ESR %08X: classe 0x%02X - %s", esr, ec, what);
}

} // namespace fnsd
