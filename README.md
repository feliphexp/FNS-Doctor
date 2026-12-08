# FNS Doctor (CrashDecoder para Nintendo Switch)

Homebrew utilitário para Nintendo Switch desbloqueado (**Atmosphère**) projetado para ler os relatórios de crash gerados pelo sistema e convertê-los em diagnósticos diretos, legíveis e acionáveis — sem precisar tirar o cartão SD, procurar offsets no PC ou decorar códigos hexadecimais.

Inclui:
- **Aplicação standalone (`FNS-Doctor.nro`)**: interface nativa estilo Horizon OS Dark com navegação por D-Pad/analógico e touch screen.
- **Overlay Tesla (`FNS-Doctor.ovl`)**: consulte o último crash e execute ações rápidas sem sair do jogo (`L + Baixo + R3`).

---

## Principais Recursos

### 1. Linha do Tempo e Triagem Automática
- Lê automaticamente `/atmosphere/crash_reports/`, `/atmosphere/fatal_errors/` (incluindo dumps binários `AFE2`), `/atmosphere/fatal_reports/` e `/atmosphere/erpt_reports/` (incluindo `msgpack`).
- **Destaque do Último Crash**: abre diretamente no erro mais recente ao iniciar o app ou o overlay.
- **Agrupamento de falhas repetidas**: agrupa crashes consecutivos com a mesma assinatura (`xN`), evitando poluição quando um tema ou sysmodule entra em loop.
- **Status de resolução**: marque cada incidente como `Novo`, `Analisado`, `Resolvido` ou `Arquivado` (salvo em `/switch/FNS-Doctor/state.json`).

### 2. Tradutor de Códigos de Erro, Title IDs e Módulo Suspeito
- Interpreta códigos `XXXX-YYYY` e `Result` hexadecimais do Horizon OS / Atmosphère, separando módulo, descrição e explicação em linguagem simples.
- Traduz Title IDs de 16 dígitos para nomes legíveis: módulos do sistema, applets (`0100000000001000` -> Menu HOME / qlaunch), sysmodules populares (`MissionControl`, `sys-clk`, `SaltyNX`, `nx-ovlloader`, `emuiibo`, `sys-patch`, etc.) e jogos instalados no console (via serviço `ns`).
- Analisa `PC`, `LR` e **Stack Trace** para apontar o módulo suspeito e diferenciar falhas ocorridas em bibliotecas do sistema (`nnSdk`, `subsdk`) de falhas disparadas por módulos de terceiros.

### 3. Motor de Diagnóstico e Ações Guiadas
- Cruza padrões conhecidos:
  - Tema customizado incompatível quebrando o Menu HOME (`qlaunch`);
  - Esgotamento de memória/sessões (`OutOfSessions`, `OutOfMemory`, `OutOfResource`) com excesso de sysmodules;
  - Crash direto em sysmodules homebrew ou no carregador de overlays (`nx-ovlloader` / `overlayDisp`);
  - Conflitos de mods/cheats em `/atmosphere/contents/<TitleID>/`;
  - Falhas de assinatura no Loader (`sigpatches` / `sys-patch`) e erros de cartão SD (`FS` / `SDMMC`).
- Detecta **alterações recentes no cartão SD** (temas, overlays e sysmodules modificados perto do horário do crash).
- **Ações seguras com confirmação e aviso de reinício**:
  - Desativar/reativar `boot2.flag` de sysmodules não essenciais;
  - Mover temas, overlays ou pastas suspeitas em `/atmosphere/contents/` para **quarentena** (`/switch/FNS-Doctor/quarantine/`), com restauração em 1 clique.

### 4. Inspeção Técnica Sob Demanda & Comparação
- **Modo Simples vs. Modo Técnico**: tela principal limpa e direta, com aba dedicada **Detalhes Técnicos** (registradores, stack trace, módulos carregados e visualizador de Raw Log / Hex Dump).
- **Comparar Crashes (A vs B)**: compara dois relatórios lado a lado destacando diferenças e listando módulos presentes apenas em A ou apenas em B.

### 5. Organização, Exportação e Base Extensível (`signatures.json`)
- **Exportação para suporte**: gera arquivos `.txt` limpos em `/switch/FNS-Doctor/exports/` com código do erro, módulo suspeito, versão do HOS/Atmosphère, sysmodules ativos e topo do stack trace.
- **Limpeza segura**: arquivar resolvidos, apagar relatórios com mais de 30 dias e esvaziar arquivo morto sem tocar em pastas críticas.
- **Regras atualizáveis sem recompilar**: na primeira execução, instala `/switch/FNS-Doctor/signatures.json` no SD. Você pode editar/adicionar novos Title IDs, códigos de erro e regras de diagnóstico diretamente nesse arquivo e recarregar na aba **Ferramentas**.

---

## Instalação no Cartão SD

Extraia o pacote `FNS-Doctor-v1.0.0-SD.zip` (da página de [Releases](../../releases)) na raiz do cartão SD, ou copie manualmente:

```text
sdmc:/
├── switch/
│   ├── FNS-Doctor/
│   │   ├── FNS-Doctor.nro
│   │   └── signatures.json
│   └── .overlays/
│       └── FNS-Doctor.ovl   (opcional — requer Tesla Menu / Ultrahand)
```

---

## Controles (App Standalone)

| Botão | Ação |
| --- | --- |
| `L` / `R` | Alternar entre abas (Último Crash, Linha do Tempo, Detalhes Técnicos, Comparar, Ferramentas) |
| `D-Pad` / `Analógico` / `Touch` | Navegar e rolar |
| `A` | Executar ação selecionada / abrir diagnóstico / confirmar |
| `B` | Cancelar modal |
| `Y` | Mudar status (Diagnóstico) / Agrupar repetições (Linha do Tempo) / Alternar Raw Log (Técnico) |
| `X` | Exportar resumo de suporte / Alternar filtro (Linha do Tempo) |
| `ZL` / `ZR` | Marcar Crash A/B (Linha do Tempo) / Trocar seção (Ferramentas) / Paginar (Técnico) |
| `-` | Recarregar relatórios / Arquivar item |
| `+` | Sair |

---

## Como Compilar

Requer **devkitPro** (`devkitA64`, `libnx`, `switch-sdl2`, `switch-sdl2_ttf`):

```bash
git clone --recursive https://github.com/feliphexp/FNS-Doctor.git
cd FNS-Doctor
make dist
```

No Windows com devkitPro MSYS2 instalado, basta executar `build.bat`.

---

## Licença

MIT
