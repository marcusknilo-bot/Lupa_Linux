#pragma once

#include <string>
#include <vector>

namespace LupaLinux {

// Backends candidatos. Nesta etapa somente X11 está implementado: os dois
// valores Wayland descrevem opções futuras, não compatibilidade atual.
enum class GraphicsBackend {
    Unknown,
    X11,
    WaylandGnome,
    WaylandPipeWire
};

const char* backendName(GraphicsBackend backend);
bool backendImplemented(GraphicsBackend backend);

// O que a lupa consegue enxergar do ambiente gráfico. Em X11 a lupa desenha
// janelas X (e o papel de parede publicado em _XROOTPMAP_ID). Em ambientes como
// Cinnamon e GNOME Shell, o painel, o menu e o papel de parede são desenhados
// dentro do próprio compositor, sem janela X, e por isso não aparecem na lupa.
struct DesktopInfo {
    bool connected = false;
    bool isWayland = false;
    bool ambiguous = false;       // indicadores conflitantes/insuficientes
    std::string session;          // $XDG_CURRENT_DESKTOP
    std::string sessionType;      // $XDG_SESSION_TYPE
    std::string waylandDisplay;   // $WAYLAND_DISPLAY
    GraphicsBackend recommendedBackend = GraphicsBackend::Unknown;

    // Recursos opcionais, detectados somente em sessões Wayland
    bool hasGnomeMagnifier = false;   // org.gnome.Magnifier no D-Bus da sessão
    bool hasPortalDesktop = false;    // org.freedesktop.portal.Desktop no D-Bus
    bool hasEvdevAccess = false;      // leitura de /dev/input/event*

    std::string windowManager;    // _NET_WM_NAME do gerenciador de janelas
    bool compositing = false;     // há um compositor (dono de _NET_WM_CM_S0)
    int clients = 0;              // janelas em _NET_CLIENT_LIST
    int hiddenClients = 0;        // minimizadas (WM_STATE Iconic / _NET_WM_STATE_HIDDEN)
    int docks = 0;                // painéis / barras de tarefas (_NET_WM_WINDOW_TYPE_DOCK)
    int desktops = 0;             // janelas de área de trabalho (_NET_WM_WINDOW_TYPE_DESKTOP)
    bool rootPixmap = false;      // papel de parede publicado em _XROOTPMAP_ID / ESETROOT_PMAP_ID

    static DesktopInfo query();

    // Avisos sobre o que não vai aparecer na lupa (vazio se estiver tudo bem)
    std::vector<std::string> warnings() const;
    std::string report() const;
};

} // namespace LupaLinux
