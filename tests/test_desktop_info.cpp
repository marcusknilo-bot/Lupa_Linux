// Testes simulados da classificação do ambiente gráfico. Nenhum deles é teste
// de sessão gráfica real: as variáveis de ambiente e um arquivo temporário
// substituem o socket Wayland, e DISPLAY aponta para um display inexistente.

#include "DesktopInfo.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

using namespace LupaLinux;

namespace {

int failures = 0;
std::string socketDir;

void check(bool ok, const std::string& what) {
    std::printf("  [%s] %s\n", ok ? "ok" : "FALHOU", what.c_str());
    if (!ok) ++failures;
}

void set(const char* name, const char* value) { setenv(name, value, 1); }
void clear(const char* name) { unsetenv(name); }

void reset() {
    clear("XDG_SESSION_TYPE");
    clear("XDG_CURRENT_DESKTOP");
    clear("WAYLAND_DISPLAY");
    clear("DISPLAY");
    clear("XDG_RUNTIME_DIR");
    clear("DBUS_SESSION_BUS_ADDRESS"); // evita consultas ao D-Bus real
}

void makeSocket(const std::string& name) {
    const std::string path = socketDir + "/" + name;
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (f) std::fclose(f);
}

void removeSocket(const std::string& name) {
    unlink((socketDir + "/" + name).c_str());
}

} // namespace

int main() {
    char templateDir[] = "/tmp/lupa_detect_XXXXXX";
    char* created = mkdtemp(templateDir);
    if (!created) {
        std::printf("FALHOU: não foi possível criar diretório temporário\n");
        return 1;
    }
    socketDir = created;
    const std::string wsock = "wayland-test";
    const std::string wpath = socketDir + "/wayland-abs";

    std::printf("Cenário 1 — X11 nativo (DISPLAY presente, sem WAYLAND_DISPLAY)\n");
    reset();
    set("DISPLAY", ":999"); // inexistente: não toca na sessão gráfica real
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.recommendedBackend == GraphicsBackend::X11, "backend sugerido = x11");
        check(!d.isWayland && !d.ambiguous, "sem classificação Wayland/ambígua");
        check(backendImplemented(d.recommendedBackend), "backend implementado");
    }

    std::printf("Cenário 2 — X11 com WAYLAND_DISPLAY residual (socket ausente)\n");
    reset();
    set("XDG_SESSION_TYPE", "x11");
    set("DISPLAY", ":999");
    set("XDG_RUNTIME_DIR", socketDir.c_str());
    set("WAYLAND_DISPLAY", "wayland-inexistente");
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.recommendedBackend == GraphicsBackend::X11, "continua x11");
        check(!d.isWayland && !d.ambiguous, "variável residual não gera falso positivo");
        check(backendImplemented(d.recommendedBackend), "lupa não é bloqueada");
    }

    std::printf("Cenário 3 — Wayland com WAYLAND_DISPLAY e socket ativo (simulado)\n");
    reset();
    set("XDG_SESSION_TYPE", "wayland");
    set("XDG_RUNTIME_DIR", socketDir.c_str());
    set("WAYLAND_DISPLAY", wsock.c_str());
    makeSocket(wsock);
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.isWayland && d.connected, "Wayland detectado com socket");
        check(!backendImplemented(d.recommendedBackend), "backend Wayland não implementado");
        check(d.report().find("Backend implementado nesta versão") != std::string::npos,
              "diagnóstico explica a limitação");
    }

    std::printf("Cenário 4 — Wayland sem DISPLAY e sem WAYLAND_DISPLAY (simulado)\n");
    reset();
    set("XDG_SESSION_TYPE", "wayland");
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.isWayland && !d.connected, "Wayland detectado pelo tipo de sessão");
        check(!backendImplemented(d.recommendedBackend), "recusa sem backend");
    }

    std::printf("Cenário 5 — XWayland (tipo wayland + DISPLAY) não é X11 nativo\n");
    reset();
    set("XDG_SESSION_TYPE", "wayland");
    set("DISPLAY", ":999");
    set("XDG_RUNTIME_DIR", socketDir.c_str());
    set("WAYLAND_DISPLAY", wsock.c_str());
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.isWayland, "classificado como Wayland");
        check(!backendImplemented(d.recommendedBackend), "backend X11 não é considerado compatível");
    }

    std::printf("Cenário 6 — conflito explícito (tipo x11 + socket Wayland ativo)\n");
    reset();
    set("XDG_SESSION_TYPE", "x11");
    set("DISPLAY", ":999");
    set("XDG_RUNTIME_DIR", socketDir.c_str());
    set("WAYLAND_DISPLAY", wsock.c_str());
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.recommendedBackend == GraphicsBackend::X11, "XDG_SESSION_TYPE prevalece");
        check(d.ambiguous, "conflito registrado explicitamente");
        check(!d.warnings().empty(), "aviso emitido (decisão não silenciosa)");
    }

    std::printf("Cenário 7 — variáveis insuficientes\n");
    reset();
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.recommendedBackend == GraphicsBackend::Unknown && d.ambiguous, "ambiente indeterminado");
        check(!backendImplemented(d.recommendedBackend), "lupa recusa iniciar sem backend seguro");
        check(d.report().find("indeterminado") != std::string::npos, "diagnóstico mostra indeterminação");
    }

    std::printf("Cenário 8 — XDG_SESSION_TYPE em caixa alta (simulado)\n");
    reset();
    set("XDG_SESSION_TYPE", "Wayland");
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.isWayland, "comparação sem distinção de caixa");
    }

    std::printf("Cenário 9 — WAYLAND_DISPLAY sem XDG_RUNTIME_DIR não gera falso positivo\n");
    reset();
    set("DISPLAY", ":999");
    set("WAYLAND_DISPLAY", "wayland-sem-runtime");
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.recommendedBackend == GraphicsBackend::X11 && !d.ambiguous, "X11 mantido");
    }

    std::printf("Cenário 10 — socket Wayland absoluto, sem tipo declarado (simulado)\n");
    reset();
    set("WAYLAND_DISPLAY", wpath.c_str());
    makeSocket("wayland-abs");
    {
        DesktopInfo d = DesktopInfo::query();
        check(d.isWayland && d.connected, "socket absoluto reconhecido");
        check(d.ambiguous, "evidência parcial marcada como ambígua");
    }

    removeSocket(wsock);
    removeSocket("wayland-abs");
    rmdir(socketDir.c_str());
    reset();

    std::printf("\nCenários simulados; nenhuma sessão Wayland real foi utilizada.\n");
    if (failures) {
        std::printf("\n%d verificação(ões) falharam\n", failures);
        return 1;
    }
    std::printf("\nTodos os testes de detecção passaram\n");
    return 0;
}
