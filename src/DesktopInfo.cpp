#include "DesktopInfo.h"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <sstream>
#include <unistd.h>

namespace LupaLinux {

namespace {

// Lê uma propriedade inteira; devolve os itens (32 bits vêm como long no Xlib)
std::vector<unsigned long> readList(Display* d, Window w, const char* name, Atom type) {
    std::vector<unsigned long> out;
    Atom actual = 0;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(d, w, XInternAtom(d, name, False), 0, 4096, False, type, &actual, &format, &count,
                           &after, &data) == Success && data) {
        if (format == 32) {
            const unsigned long* items = reinterpret_cast<const unsigned long*>(data);
            out.assign(items, items + count);
        }
        XFree(data);
    }
    return out;
}

std::string readUtf8(Display* d, Window w, const char* name) {
    std::string out;
    Atom actual = 0;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(d, w, XInternAtom(d, name, False), 0, 256, False, AnyPropertyType, &actual, &format,
                           &count, &after, &data) == Success && data) {
        if (format == 8) out.assign(reinterpret_cast<const char*>(data), count);
        XFree(data);
    }
    return out;
}

bool contains(const std::vector<unsigned long>& list, Atom atom) {
    for (unsigned long a : list) {
        if (a == atom) return true;
    }
    return false;
}

int ignoreErrors(Display*, XErrorEvent*) { return 0; } // janela que sumiu no meio da leitura

// Pergunta ao D-Bus da sessão se um serviço está ativo. Nenhum serviço é
// obrigatório: sem barramento, sem dbus-send ou sem o dono, apenas responde
// "não" (a saída e o código de erro são descartados).
bool hasDbusOwner(const char* serviceName) {
    if (const char* bus = std::getenv("DBUS_SESSION_BUS_ADDRESS")) {
        if (!*bus) return false;
    } else {
        return false;
    }
    std::string cmd = "dbus-send --session --reply-timeout=500 --print-reply "
                      "--dest=org.freedesktop.DBus /org/freedesktop/DBus "
                      "org.freedesktop.DBus.NameHasOwner string:";
    cmd += serviceName;
    cmd += " 2>/dev/null";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return false;
    std::string out;
    char buf[256];
    while (fgets(buf, sizeof(buf), p)) out += buf;
    const int status = pclose(p);
    return status == 0 && out.find("boolean true") != std::string::npos;
}

bool canReadInputEvents() {
    DIR* dir = opendir("/dev/input");
    if (!dir) return false;
    bool ok = false;
    while (dirent* ent = readdir(dir)) {
        if (std::string(ent->d_name).compare(0, 5, "event") == 0) {
            const std::string path = std::string("/dev/input/") + ent->d_name;
            if (access(path.c_str(), R_OK) == 0) {
                ok = true;
                break;
            }
        }
    }
    closedir(dir);
    return ok;
}

std::string envOrEmpty(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

} // namespace

const char* backendName(GraphicsBackend backend) {
    switch (backend) {
        case GraphicsBackend::X11: return "x11";
        case GraphicsBackend::WaylandGnome: return "wayland-gnome";
        case GraphicsBackend::WaylandPipeWire: return "wayland-pipewire";
        default: return "indisponível";
    }
}

bool backendImplemented(GraphicsBackend backend) {
    // Importante: não anunciar compatibilidade Wayland antes de existir o backend.
    return backend == GraphicsBackend::X11;
}

DesktopInfo DesktopInfo::query() {
    DesktopInfo info;
    info.session = envOrEmpty("XDG_CURRENT_DESKTOP");
    info.sessionType = envOrEmpty("XDG_SESSION_TYPE");
    info.waylandDisplay = envOrEmpty("WAYLAND_DISPLAY");
    // XWayland also faz parte de uma sessão Wayland: não tratar DISPLAY como
    // compatibilidade X11 completa nesse caso.
    info.isWayland = info.sessionType == "wayland" || !info.waylandDisplay.empty();

    if (info.isWayland) {
        if (!info.waylandDisplay.empty()) {
            const std::string runtimeDir = envOrEmpty("XDG_RUNTIME_DIR");
            if (!info.waylandDisplay.empty() && info.waylandDisplay[0] == '/') {
                info.connected = access(info.waylandDisplay.c_str(), F_OK) == 0;
            } else if (!runtimeDir.empty()) {
                const std::string socket = runtimeDir + "/" + info.waylandDisplay;
                info.connected = access(socket.c_str(), F_OK) == 0;
            } else {
                info.connected = true; // não dá para verificar o socket sem XDG_RUNTIME_DIR
            }
        }
        info.hasGnomeMagnifier = hasDbusOwner("org.gnome.Magnifier");
        info.hasPortalDesktop = hasDbusOwner("org.freedesktop.portal.Desktop");
        info.hasEvdevAccess = canReadInputEvents();
        // O nome da sessão não é prova de que GNOME está presente: só sugerir
        // wayland-gnome quando o serviço org.gnome.Magnifier responder.
        if (info.hasGnomeMagnifier) {
            info.recommendedBackend = GraphicsBackend::WaylandGnome;
        } else if (info.hasPortalDesktop) {
            info.recommendedBackend = GraphicsBackend::WaylandPipeWire;
        }
        return info;
    }

    info.recommendedBackend = GraphicsBackend::X11;
    Display* d = XOpenDisplay(nullptr);
    if (!d) return info;
    info.connected = true;
    auto previous = XSetErrorHandler(ignoreErrors);
    Window root = DefaultRootWindow(d);

    auto check = readList(d, root, "_NET_SUPPORTING_WM_CHECK", XA_WINDOW);
    if (!check.empty()) info.windowManager = readUtf8(d, check[0], "_NET_WM_NAME");

    std::string cm = "_NET_WM_CM_S" + std::to_string(DefaultScreen(d));
    info.compositing = XGetSelectionOwner(d, XInternAtom(d, cm.c_str(), False)) != None;

    info.rootPixmap = !readList(d, root, "_XROOTPMAP_ID", XA_PIXMAP).empty() ||
                      !readList(d, root, "ESETROOT_PMAP_ID", XA_PIXMAP).empty();

    const Atom dock = XInternAtom(d, "_NET_WM_WINDOW_TYPE_DOCK", False);
    const Atom desktop = XInternAtom(d, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    const Atom hidden = XInternAtom(d, "_NET_WM_STATE_HIDDEN", False);
    for (unsigned long w : readList(d, root, "_NET_CLIENT_LIST", XA_WINDOW)) {
        ++info.clients;
        auto types = readList(d, w, "_NET_WM_WINDOW_TYPE", XA_ATOM);
        if (contains(types, dock)) ++info.docks;
        if (contains(types, desktop)) ++info.desktops;
        auto wmState = readList(d, w, "WM_STATE", AnyPropertyType);
        if ((!wmState.empty() && wmState[0] == IconicState) ||
            contains(readList(d, w, "_NET_WM_STATE", XA_ATOM), hidden)) {
            ++info.hiddenClients;
        }
    }

    XSync(d, False);
    XSetErrorHandler(previous);
    XCloseDisplay(d);
    return info;
}

std::vector<std::string> DesktopInfo::warnings() const {
    std::vector<std::string> out;
    if (isWayland) {
        out.push_back("sessão Wayland detectada: esta versão ainda não tem backend Wayland implementado "
                      "(somente X11 está operacional); a lupa não inicia nesta sessão.");
        if (!hasGnomeMagnifier && !hasPortalDesktop) {
            out.push_back("nem org.gnome.Magnifier nem xdg-desktop-portal estão ativos no D-Bus da sessão.");
        }
        if (!hasEvdevAccess) {
            out.push_back("sem permissão de leitura em /dev/input/event*; atalhos globais dependerão de um portal.");
        }
        return out;
    }
    if (!connected || clients == 0) return out; // sem gerenciador de janelas: nada a dizer
    if (docks == 0) {
        out.push_back("nenhum painel/barra de tarefas é uma janela X. Se houver um (Cinnamon, GNOME Shell), "
                      "ele é desenhado pelo compositor e não aparece na lupa.");
    }
    if (desktops == 0 && !rootPixmap) {
        out.push_back("o papel de parede não é uma janela nem está em _XROOTPMAP_ID; na lupa o fundo fica preto.");
    }
    return out;
}

std::string DesktopInfo::report() const {
    std::ostringstream o;
    o << "Diagnóstico do ambiente gráfico (para relatar problemas)\n";
    if (isWayland) {
        o << "  Protocolo: Wayland (WAYLAND_DISPLAY=" << (waylandDisplay.empty() ? "?" : waylandDisplay)
          << ", XDG_SESSION_TYPE=" << (sessionType.empty() ? "?" : sessionType) << ")\n"
          << "  Sessão: " << (session.empty() ? "?" : session) << "\n"
          << "  Socket Wayland acessível: " << (waylandDisplay.empty() ? "não informado" : (connected ? "sim" : "não")) << "\n"
          << "  Portal Desktop (ScreenCast/GlobalShortcuts): " << (hasPortalDesktop ? "sim" : "não") << "\n"
          << "  Lupa nativa GNOME (org.gnome.Magnifier): " << (hasGnomeMagnifier ? "sim" : "não") << "\n"
          << "  Acesso a /dev/input/event*: " << (hasEvdevAccess ? "sim" : "não") << "\n"
          << "  Backend sugerido: " << backendName(recommendedBackend) << "\n"
          << "  Backend implementado nesta versão: Somente x11 (Wayland ainda não implementado)\n";
        for (const auto& line : warnings()) o << "  Aviso: " << line << "\n";
        return o.str();
    }
    if (!connected) {
        o << "  Não foi possível abrir o display X11 (DISPLAY=" << (std::getenv("DISPLAY") ? std::getenv("DISPLAY") : "")
          << ").\n";
        return o.str();
    }
    const char* sessionType = std::getenv("XDG_SESSION_TYPE");
    o << "  Sessão: " << (session.empty() ? "?" : session) << " (" << (sessionType ? sessionType : "?") << ")\n"
      << "  Gerenciador de janelas: " << (windowManager.empty() ? "nenhum/desconhecido" : windowManager) << "\n"
      << "  Compositor ativo: " << (compositing ? "sim" : "não") << "\n"
      << "  Janelas de aplicativos: " << clients << " (minimizadas: " << hiddenClients << ")\n"
      << "  Painéis (dock): " << docks << " | Janelas de área de trabalho: " << desktops << "\n"
      << "  Papel de parede em _XROOTPMAP_ID: " << (rootPixmap ? "sim" : "não") << "\n"
      << "  Backend em uso: " << backendName(recommendedBackend) << " (implementado)\n";
    auto w = warnings();
    if (w.empty()) o << "  Tudo o que aparece na tela é visível para a lupa.\n";
    for (const auto& line : w) o << "  Aviso: " << line << "\n";
    return o.str();
}

} // namespace LupaLinux
