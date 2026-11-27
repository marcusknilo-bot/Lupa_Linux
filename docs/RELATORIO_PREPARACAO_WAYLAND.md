# Relatório técnico — Preparação arquitetural para Wayland

Branch: `preparacao-wayland`, criada sobre o baseline `ad148b2` (`Lupa_Linux-main`).
Escopo desta etapa: corrigir o keycode da tecla TLDE, revisar o contrato `IMagnifier`, revisar a detecção do ambiente gráfico, registrar tudo em commits separados.
**Nenhum backend Wayland foi implementado.** A pasta experimental `Lupa_Linux/` não foi utilizada.

## Contexto das etapas anteriores (já commitadas)

| Commit | Conteúdo |
|---|---|
| `ccfbd7e` | Etapa 1: `IMagnifier` ampliado com serviços de backend; `MagnifierLinux.h` passou a usar `override` e `using Monitors = IMagnifier::Monitors`. |
| `b5de858` | Etapa 2: keysyms migrados de `XK_*`/Xlib para XKBcommon, com os mesmos valores; `Makefile` com `pkg-config xkbcommon`; primeira versão de `tilde_hardware_keycode()`. |
| `4fba858` | Etapa 3: `GraphicsBackend`, detecção em `DesktopInfo`, seleção e recusa de Wayland em `main.cpp`. |
| `35ae479` | Relatório da auditoria somente leitura. |

`src/MagnifierLinux.cpp`, `src/InputManager.cpp` e `include/InputManager.h` **permanecem idênticos ao baseline**. Nenhuma dependência X11 foi removida; `-lxkbcommon` foi acrescentado. O formato de `lupa_linux.conf` não mudou.

---

## A. Correção do teclado (commit `478c66d`)

### Causa exata do defeito

A versão anterior de `ui/lupa_linux_ui.py::tilde_hardware_keycode()` procurava o símbolo `grave` ou `~` **no nível 0** do mapa do GDK e, não o encontrando (ABNT2: a TLDE produz apóstrofo, e `grave` está em outro nível de outra tecla), caía em um fallback que somava 8 ao código 49 **quando `WAYLAND_DISPLAY` estava definido**. Ocorreram três erros simultâneos:

1. **Deslocamento duplo:** o valor 49 já é `evdev + 8` (convenção do `hardware_keycode` do GDK, tanto no X11 com keycodes evdev quanto no Wayland). Somar 8 outra vez produziu **57**, que corresponde a evdev 49 = `KEY_N`, outra tecla física.
2. **Simulação inválida:** o valor 57 foi medido definindo `WAYLAND_DISPLAY` enquanto o GDK continuava rodando no backend X11 — o processo não pertencia a uma sessão Wayland.
3. **Origem mal documentada:** o comentário chamava 49 de “código evdev de TLDE”; o código evdev real é **41** (`/usr/include/linux/input-event-codes.h`, `KEY_GRAVE`). No XKB, `/usr/share/X11/xkb/keycodes/evdev` define `<TLDE> = 49` — isto é, 41 + 8.

### Convenção adotada

| Fonte | Valor para a tecla física TLDE |
|---|---|
| Linux evdev `KEY_GRAVE` | 41 |
| XKB `keycodes/evdev` (`<TLDE>`) | 49 |
| `GdkEventKey.hardware_keycode` no X11 (keycodes evdev) | 49 |
| `GdkEventKey.hardware_keycode` no Wayland (evdev + 8) | 49 |

Conclusão: **o código GDK correto é 49 nos dois backends**; não existe acréscimo dependente da sessão.

### Implementação

`EVDEV_KEY_GRAVE = 41`, `GDK_KEYCODE_OFFSET = 8` e `TLDE_GDK_KEYCODE = 49` documentam a origem dos números. O novo helper `tilde_keycode_from_keymap(keymap)`:

1. consulta `get_entries_for_keycode(49)` — identificação **física**, que não depende do símbolo do nível 0 (corrige ABNT2 e US);
2. se o código não existir no mapa, procura `grave`, `asciitilde`, `dead_grave` e `dead_tilde` em **qualquer nível/grupo** (aproximação para layouts não-evdev);
3. se nada for encontrado, devolve 49.

`tilde_hardware_keycode()` apenas obtém o `Gdk.Display`/`Gdk.Keymap` e chama o helper. **Não consulta `WAYLAND_DISPLAY` nem `XDG_SESSION_TYPE`**, eliminando a soma dependente de ambiente. A API do GDK3 foi respeitada: `get_entries_for_keycode()` devolve `(count, keys, keyvals)` e `get_entries_for_keyval()` devolve `(count, keys)`.

### Testes

`tests/test_ui_tilde.py` (incluído em `make test`): X11/ABNT2, Wayland/ABNT2 (unitário), X11/US, Wayland/US (unitário), mapa indisponível, mapa vazio, símbolo fora do nível 0, ausência de deslocamento duplo (≠57), `WAYLAND_DISPLAY` residual e integração com o GDK/X11 real (retornou 49).

### Limitações

Os cenários chamados “Wayland” são **testes unitários com mapa falso**, usando a convenção evdev + 8; não comprovam funcionamento em sessão Wayland real. O fallback por símbolo continua sendo uma aproximação em layouts com keycodes não-evdev. Nenhum teste com `Gdk.Seat` real ou compositor Wayland foi executado.

---

## B. Contrato `IMagnifier` (commit `e88b324`)

### Problemas encontrados

`setMonitorsChangedCallback()` era virtual com corpo vazio, e `isReady()`, `getWidth()`, `getHeight()`, `queryPointer()`, `warpPointer()` e `queryMonitors()` tinham implementações padrão (`true`, `1920×1080`, `(0,0)`, lista vazia). Um backend Wayland incompleto poderia herdar esses valores e aparentar funcionar: “pronto” sem inicialização, ponteiro fixo na origem, nenhum monitor.

### Avaliação dos métodos

| Método | Natureza | Observação para Wayland |
|---|---|---|
| `initialise()` / `update()` / `render()` / `shutdown()` | essenciais, já puros | renderização Wayland exige superfície pronta; `isReady()` deve refletir isso. |
| `isReady()` | essencial | deve ser `true` somente após inicialização real. |
| `getWidth()` / `getHeight()` | essenciais | área útil em pixels; não devem ser números inventados. |
| `queryPointer()` | essencial para `Camera`/`Reading` | depende do compositor (por exemplo, protocolos de entrada/captura); sem permissão, a implementação deve ser explícita. |
| `warpPointer()` | essencial para o modo leitura | pode ser **impossível** em Wayland; não deve ser fingido. |
| `queryMonitors()` | essencial | virá de `wl_output`; lista vazia documentada como “não suportado/desconhecido”. |
| `setMonitorsChangedCallback()` | essencial | notificação pode chegar na thread do backend; consumidores devem sincronizar. |

Nenhum desses métodos exige X11 na assinatura: `Monitors` usa `Rect2D`/`Point2D`/`std::vector`.

### Alteração realizada

Os sete métodos passaram a ser **puramente virtuais**, com documentação de unidades (pixels), espaço de coordenadas (origem no canto superior esquerdo, Y crescendo para baixo), validade dos dados do callback e limitações do compositor. Não foi criado um mecanismo de capacidades explícitas: ele adicionaria uma segunda API a ser mantida e mais uma fonte de inconsistência, sem benefício imediato — a obrigatoriedade de implementar cada método já impede o backend silencioso, e `backendImplemented()` continua sendo a única autoridade sobre o que está pronto. `src/MagnifierLinux.cpp` **não foi modificado**: a implementação X11 já sobrescrevia todos os métodos. O `FakeMagnifier` de `tests/test_camera.cpp` passou a implementá-los explicitamente.

### Recomendações para o backend Wayland

Implementar `queryPointer()` e `warpPointer()` primeiro como “não suportado” explícito, e só então ligá-los a protocolos do compositor. `queryMonitors()` deve sincronizar atualizações de `wl_output`; o callback deve entregar um *snapshot* por valor, nunca uma referência a estrutura mutável interna. Antes de habilitar `GraphicsBackend::Wayland*`, validar `isReady()` em sessão real.

---

## C. Detecção do ambiente (commit `2e3f62e`)

### Critérios adotados

1. `XDG_SESSION_TYPE` (comparado sem distinção de caixa) é o critério **primário**; `wayland` ⇒ sessão Wayland, inclusive com `DISPLAY` presente (XWayland).
2. `WAYLAND_DISPLAY` só é considerado evidência de Wayland se o socket existir: caminho absoluto ou `XDG_RUNTIME_DIR/<display>`, verificado por `access(F_OK)`.
3. `x11` declarado com `WAYLAND_DISPLAY` residual (socket ausente) continua sendo X11, **sem falso positivo**.
4. `x11` declarado com socket Wayland ativo ⇒ X11 mantido, mas `ambiguous = true` e aviso explícito (decisão não silenciosa).
5. Sem tipo declarado, mas com socket ativo ⇒ Wayland, também marcado como ambíguo (evidência parcial).
6. Sem `DISPLAY`, sem tipo e sem socket ativo ⇒ `Unknown` + `ambiguous`; o programa recusa iniciar (código 2).
7. `DISPLAY` presente, sem tipo e sem Wayland confirmado ⇒ X11 implícito.

`backendImplemented()` continua retornando `true` apenas para `X11`. A proteção contra X11 em sessão Wayland/XWayland foi preservada; nenhum backend Wayland foi habilitado. `warnings()` e `report()` agora mostram a ambiguidade, e `main.cpp` distingue a recusa por Wayland da recusa por ambiente indeterminado.

### Cenários testados

`tests/test_desktop_info.cpp` (incluído em `make test`) cobre 10 cenários simulados: X11 nativo; `WAYLAND_DISPLAY` residual; Wayland com socket; Wayland sem `DISPLAY`; XWayland; conflito `x11` + socket ativo; variáveis insuficientes; `XDG_SESSION_TYPE=Wayland` (caixa alta); `WAYLAND_DISPLAY` sem `XDG_RUNTIME_DIR`; socket absoluto. Além disso, `--diagnostico` foi executado na sessão X11 real e a recusa com código 2 foi verificada nos cenários Wayland e indeterminado.

### Limitações

Todos os cenários automatizados são **simulações por variáveis de ambiente e arquivo temporário**: nenhuma sessão Wayland real foi usada. A existência do arquivo de socket não é um *handshake* Wayland, e consultas D-Bus foram desativadas nos testes (sem barramento). A detecção não identifica qual compositor está por trás do socket.

---

## D. Regressão X11

- **Preservados (idênticos ao baseline):** `src/MagnifierLinux.cpp`, `src/InputManager.cpp`, `include/InputManager.h`. Nenhum algoritmo de captura GLX/XComposite/XFixes/XDamage/XRandR/XInput2, overlay, grabs ou configuração foi alterado.
- **Alterados nesta etapa:** `ui/lupa_linux_ui.py`, `tests/test_ui_tilde.py` (novo), `include/IMagnifier.h`, `tests/test_camera.cpp`, `include/DesktopInfo.h`, `src/DesktopInfo.cpp`, `src/main.cpp`, `Makefile`.
- **Compilação:** `g++ -std=c++17 -Iinclude -fsyntax-only src/main.cpp` OK; `make clean && make -j2` OK.
- **Testes:** `make test` OK — `test_camera`, `test_settings`, `test_desktop_info`, `test_ui_config.py`, `test_ui_tilde.py`.
- **Compatibilidade:** `--print-default-config` permanece byte-idêntico ao baseline (4527 bytes); `--verificar-config` produz a mesma saída/código; o backend `x11` continua selecionável na sessão real.
- **Não testado em ambiente gráfico real:** execução completa em `:0.0` (para não interferir na tela do usuário), overlay, captura e warp reais do ponteiro, grabs globais, `Gdk.Seat.grab`, sessão Wayland real, GNOME Magnifier/portais reais. Não havia Xvfb/Xephyr/Weston disponíveis.

## E. Git

- Branch: `preparacao-wayland`; baseline `ad148b2`; HEAD de código: `2e3f62e`. O commit deste relatório vem imediatamente depois (`git log -1` mostra o HEAD final).
- Commits criados nesta etapa: `478c66d` (TLDE), `e88b324` (contrato `IMagnifier`), `2e3f62e` (detecção), mais o commit documental deste relatório.
- Árvore de trabalho limpa ao final; nenhuma alteração foi feita em `main`.
- Reversão possível: `git revert <hash>` para cada commit, ou `git checkout main` para voltar ao baseline. Backup integral em `/home/Nilo/Documentos/Lupa_Linux-main-backup-preparacao-wayland`.

## F. Próximas etapas

- **Implementado:** abstração `IMagnifier` com contrato explícito, conversão de keysyms via XKBcommon, keycode TLDE correto, detecção de ambiente com classificação de ambiguidade, ponto de seleção de backend e recusa honesta do Wayland.
- **Testado apenas por simulação:** cenários Wayland de `test_ui_tilde.py` e `test_desktop_info.py`, socket Wayland falso, conflitos de variáveis.
- **Depende de sessão Wayland real:** resolução do keycode via `GdkKeymap` do seat Wayland, `Gdk.Seat.grab`, janelas/overlay, ponteiro global, `wl_output`, captura de tela.
- **Depende do compositor GNOME:** `org.gnome.Magnifier`, integração com o shell e política de elevação; a sugestão `wayland-gnome` só é feita quando o serviço responde.
- **Depende de portais e permissões:** `ScreenCast`, `GlobalShortcuts`, `InputCapture` e o consentimento do usuário; `hasPortalDesktop`/`hasEvdevAccess` são apenas sinais, não autorização.
- **Recomendação:** o projeto está pronto para **iniciar** o backend Wayland. Começar por uma implementação `IMagnifier` que declare explicitamente o que não suporta, validar o keycode em Wayland real antes de confiar nos atalhos, e habilitar `GraphicsBackend::Wayland*` em `backendImplemented()` somente quando a captura, a ampliação e o ponteiro estiverem funcionais.
