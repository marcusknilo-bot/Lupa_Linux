# Relatório técnico — Preparação arquitetural para Wayland

Branch: `preparacao-wayland` (criada sobre o commit baseline `ad148b2` do `Lupa_Linux-main`).
Escopo: apenas abstração do backend gráfico, portabilidade dos atalhos e detecção/seleção inicial de backend.
**Nenhum backend Wayland foi implementado.**

## 1. Arquivos analisados

- Etapa 1: `include/IMagnifier.h`, `include/MagnifierLinux.h`, `src/MagnifierLinux.cpp`, `include/Camera.h`, `src/Camera.cpp`, `include/Reading.h`, `src/Reading.cpp`, `include/InputManager.h`, `src/InputManager.cpp`, `src/main.cpp`.
- Etapa 2: `src/LupaSettings.cpp`, `src/SettingsFile.cpp`, `src/Reading.cpp`, `src/Camera.cpp`, `src/InputManager.cpp`, `tests/test_settings.cpp`, `tests/test_ui_config.py`, `ui/lupa_linux_ui.py`, `Makefile`.
- Etapa 3: `include/DesktopInfo.h`, `src/DesktopInfo.cpp`, `src/main.cpp`; como referência conceitual apenas, os arquivos experimentais `Lupa_Linux/include/DesktopInfo.h` e `Lupa_Linux/src/DesktopInfo.cpp`.
- Base: `Lupa_Linux-main` (original íntegro). A pasta experimental `Lupa_Linux` **não** foi usada como base; seu `InputManager.h` foi descartado.

## 2. Arquivos modificados

| Arquivo | Motivo |
|---|---|
| `include/IMagnifier.h` | Interface comum ampliada com `Monitors`, `queryPointer()`, `warpPointer()`, `queryMonitors()`, `setMonitorsChangedCallback()`, `isReady()`, `getWidth()`, `getHeight()`. |
| `include/MagnifierLinux.h` | Passou a implementar a interface ampliada (`override` reais) e a usar `using Monitors = IMagnifier::Monitors`. |
| `src/LupaSettings.cpp` | Constantes `XK_*` → `XKB_KEY_*`. |
| `src/SettingsFile.cpp` | `XStringToKeysym`, `XKeysymToString`, `XConvertCase` e `KeySym` substituídos por `xkb_keysym_from_name`, `xkb_keysym_get_name`, `xkb_keysym_to_lower` e `xkb_keysym_t`. |
| `src/Reading.cpp` | Constantes `XK_*` → `XKB_KEY_*` (mesmos valores). |
| `tests/test_settings.cpp` | Testes passaram a usar `XKB_KEY_*` e `xkbcommon/xkbcommon.h`. |
| `Makefile` | `pkg-config xkbcommon`, `-lxkbcommon` no binário e nos testes; teste deixou de depender de `-lX11` para conversão de teclas. |
| `ui/lupa_linux_ui.py` | `TILDE_KEYCODE = 49` substituído por `tilde_hardware_keycode()`, que consulta o mapa GDK e aplica o deslocamento evdev+8 do Wayland. |
| `include/DesktopInfo.h` / `src/DesktopInfo.cpp` | Detecção de `XDG_SESSION_TYPE`, `WAYLAND_DISPLAY`, serviços D-Bus e `/dev/input`; enum `GraphicsBackend` e helpers `backendName()` / `backendImplemented()`. |
| `src/main.cpp` | Consulta ao `DesktopInfo` antes de iniciar o backend; recusa explícita em Wayland (saída 2) e reuso do `desktop.warnings()` no aviso do X11. |

## 3. Arquivos novos

- `docs/RELATORIO_PREPARACAO_WAYLAND.md` (este relatório).
- Fora da árvore do projeto: backup integral em `/home/Nilo/Documentos/Lupa_Linux-main-backup-preparacao-wayland` e `/tmp/opencode/lupa_linux_main_baseline.tar.gz`. O projeto passou a ser um repositório Git com commit baseline e branch `preparacao-wayland`.

## 4. Alterações realizadas

### Etapa 1 — Abstração do backend gráfico

`IMagnifier` agora contém os serviços que antes existiam apenas em `MagnifierLinux`. As implementações padrão (`isReady() == true`, dimensões 1920×1080, ponteiro (0,0), etc.) mantêm os testes sem servidor gráfico funcionando. `MagnifierLinux` conserva suas implementações X11 e apenas passou a sobrescrever os métodos virtuais, com `Monitors` como alias do tipo da interface. `MagnifierLinux.cpp`, a câmera, as cores, o modo leitura, o `InputManager` e o mecanismo X11 não foram alterados.

### Etapa 2 — Portabilidade dos atalhos

Foi validado empiricamente que X11 e XKBcommon devolvem os mesmos valores/nomes para os símbolos usados (`grave` = 0x60, `Return` = 0xff0d, `F5` = 0xffc2, `ç`/`ccedilla` = 0xe7, `ISO_Level3_Shift` = 0xfe03, etc.). A conversão de arquivo de configuração usa XKBcommon; nomes desconhecidos continuam retornando `XKB_KEY_NoSymbol` (0), e o tratamento especial de `grave`/UTF-8 foi preservado. O formato de `lupa_linux.conf` e os valores gravados não mudam.

`InputManager.cpp` foi mantido como backend de entrada X11: `XkbKeycodeToKeysym`/`XLookupKeysym` convertem eventos do servidor X, não o formato de configuração; mudá-los sairia do escopo e alteraria comportamento. Como os valores dos keysyms são idênticos, as comparações com a configuração continuam válidas.

Na interface GTK, o keycode fixo foi removido: `tilde_hardware_keycode()` procura no mapa do GDK uma tecla com `grave`/`~` no nível base e, quando o layout não a tem nesse nível (ex.: ABNT2, onde TLDE produz apóstrofo), usa o keycode evdev de TLDE (49) com +8 no Wayland, conforme a convenção do `GdkEventKey.hardware_keycode`.

### Etapa 3 — Detecção e seleção de backend

`DesktopInfo::query()` lê as variáveis de ambiente, verifica o socket Wayland quando informado, consulta `org.gnome.Magnifier` e `org.freedesktop.portal.Desktop` via `dbus-send` com timeout de 500 ms (falha silenciosa se o barramento não existir) e verifica permissão em `/dev/input/event*`. Em Wayland, o X11 **não** é aberto; `wayland-gnome` só é sugerido se o serviço GNOME responder — o nome da sessão não é usado como prova. Em X11, a consulta original a EWMH/ICCCM foi preservada.

`GraphicsBackend` enumera `Unknown`, `X11`, `WaylandGnome`, `WaylandPipeWire`; `backendImplemented()` retorna `true` apenas para `X11`. Em sessão Wayland o programa imprime mensagem explícita e termina com código 2, sem inicializar `MagnifierLinux`. `--diagnostico` mostra recursos detectados, backend sugerido e a ressalva de que Wayland não está implementado.

## 5. Dependências adicionadas

- `libxkbcommon-dev` (versão instalada: 1.7.0); `pkg-config --cflags/--libs xkbcommon` no `Makefile`, com fallback `-lxkbcommon`.
- Nenhuma biblioteca X11 foi removida. Nenhuma biblioteca Wayland/portal foi adicionada nesta etapa.

## 6. Testes executados

| Comando | Resultado |
|---|---|
| `g++ -std=c++17 -Iinclude -fsyntax-only src/main.cpp` (baseline e após cada etapa) | OK |
| `make clean && make -j2` | OK; binário `./lupa_linux` gerado |
| `make test` (após cada etapa) | Todos os testes passaram (câmera, configuração/escrita, atalhos, `--verificar-config`, `test_ui_config.py`) |
| `python3 -m py_compile ui/lupa_linux_ui.py` | OK |
| Programa de comparação X11 × XKBcommon em `/tmp/opencode/keysym_compare.cpp` | Mesmos valores e nomes para todos os símbolos testados |
| `./lupa_linux --diagnostico` (XFCE/X11 real) | Backend em uso `x11`; 8 janelas, 2 docks, papel de parede visível |
| `env XDG_SESSION_TYPE=wayland WAYLAND_DISPLAY=wayland-0 ./lupa_linux --diagnostico` | Detecta Wayland, sugere `wayland-pipewire` e avisa que não há backend implementado |
| `env XDG_SESSION_TYPE=wayland WAYLAND_DISPLAY=wayland-0 ./lupa_linux --sem-interface` | Mensagem clara de recusa; código de saída 2 |
| `python3 -c '... tilde_hardware_keycode()'` | 49 na sessão X11/ABNT2 atual; 57 com Wayland simulado |
| `git diff --quiet ad148b2..HEAD -- include/InputManager.h src/InputManager.cpp src/MagnifierLinux.cpp` | Confirmou arquivos intactos |
| `grep -rn '^struct ReadingOverlay\|^class IMagnifier' include/` | Uma única definição de cada, em `IMagnifier.h` |

## 7. Resultados obtidos

Compilação completa e `make test` passaram após cada etapa. Não há definições duplicadas, `InputManager.h` permanece com sua estrutura original e o backend X11 continua implementado. A configuração padrão e os atalhos com `grave`, `ç`, `F5`, `F12`, `Ctrl+Alt+grave` seguem sendo aceitos e escritos no mesmo formato. A detecção integrada distingue corretamente X11 de Wayland e não anuncia compatibilidade inexistente.

## 8. Problemas encontrados

- A pasta experimental `Lupa_Linux` estava quebrada (`ReadingOverlay`/`IMagnifier` duplicados e `InputManager` destruído); foi ignorada conforme determinado. Dela só foram aproveitadas ideias de detecção, reescritas na arquitetura original.
- Não há `Xvfb`, `Xephyr`, `Weston` ou compositor Wayland instalado. Por isso não foi possível executar a lupa em servidor gráfico isolado nem validar Wayland real.
- Para não interferir na sessão X11 do usuário (a lupa cobre a tela e manipula o ponteiro), não foi feita execução gráfica completa em `:0.0`. Movimentação real do ponteiro, overlay e grabs Globais não foram testados nesta etapa; a lógica correspondente permanece a mesma do baseline.
- A captura de teclado da janela GTK (`Gdk.Seat.grab`) não foi exercitada interativamente; apenas a sintaxe e a resolução do keycode foram verificadas.

## 9. Funcionalidades preservadas

Backend X11 completo (XComposite/GLX/FBO, overlay `override-redirect`, XFixes/XDamage/XRandR/XInput2, grabs), câmera e todos os modos de rastreamento, filtros de cores, modo leitura, leitura/escrita de `lupa_linux.conf`, `--print-default-config`, `--verificar-config`, `--diagnostico`, bandeja/interface GTK, single-instance via `flock`, AT-SPI2 e todos os algoritmos de ampliação.

## 10. Pendências para a implementação Wayland

- Definir e implementar o backend: GNOME via `org.gnome.Magnifier`/KWin, portais (`ScreenCast`, `GlobalShortcuts`, `InputCapture`) com `layer-shell`, ou plugin do compositor.
- Substituir GLX por EGL; obter damage/cursor dos dados do compositor; trocar XRandR por `wl_output`.
- Resolver posição e movimentação global do ponteiro (afeta `Camera` e modo leitura) e a auto-captura da própria overlay.
- Avaliar separadamente uma interface `IInputBackend` para desacoplar os grabs X11.
- Bandeja via StatusNotifierItem (`Gtk.StatusIcon` é XEmbed), empacotamento/AppImage com bibliotecas Wayland e portais, testes em Weston/wlroots e documentação por compositor.
- Habilitar os backends Wayland em `backendImplemented()` somente quando realmente funcionais.

## Preparação para o backend Wayland — Estado atual

**Preparado:** `IMagnifier` já descreve os serviços que um backend precisa oferecer (renderização, ponteiro, monitores, dimensões e prontidão), com tipos independentes de X11; MagnifierLinux implementa essa interface sem alterar seu código; keysyms da configuração são XKBcommon (compatíveis com X11 e Wayland); o keycode da tecla `grave` na interface GTK é resolvido por backend; `DesktopInfo` detecta sessão, portais, serviço GNOME e recursos de entrada; `main.cpp` já possui o ponto de seleção de backend e recusa Wayland com mensagem clara.

**Ainda depende de implementação:** captura de tela e renderização em Wayland, entrada global equivalente aos grabs X11, ponteiro global, superfície de overlay, monitores via `wl_output`, bandeja em Wayland, empacotamento e testes gráficos. Nenhum desses itens foi iniciado nesta tarefa.
