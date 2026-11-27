"""Testes da resolução do keycode GDK da tecla física TLDE.

Os cenários rotulados "Wayland" são UNITÁRIOS: usam um mapa falso com a
convenção de códigos do GDK (evdev + 8). Eles não comprovam funcionamento em
sessão Wayland real. O único teste de integração abaixo usa o GDK/X11
efetivamente disponível; Wayland real não foi simulado por variáveis de
ambiente (isso produziria conclusões inválidas).
"""

import os
import sys
from types import SimpleNamespace

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ui"))

try:
    import lupa_linux_ui as ui
except Exception as exc:  # pragma: no cover - depende da instalação de GTK
    print(f"  [skip] GTK/GDK indisponível: {exc}")
    print("\nTestes de TLDE não executados (sem GTK/GDK)")
    sys.exit(0)

failures = 0
Gdk = ui.Gdk


def check(ok, what):
    global failures
    print(f"  [{'ok' if ok else 'FALHOU'}] {what}")
    if not ok:
        failures += 1


def key(code, keyval, group=0, level=0):
    return SimpleNamespace(keycode=code, keyval=keyval, group=group, level=level)


class FakeKeymap:
    """Mapa mínimo com a mesma API usada pelo código de produção."""

    def __init__(self, by_code=None, by_val=None, fail_code=False):
        self.by_code = by_code or {}
        self.by_val = by_val or {}
        self.fail_code = fail_code

    def get_entries_for_keycode(self, code):
        if self.fail_code:
            raise RuntimeError("mapa de teclas indisponível")
        entries = self.by_code.get(code, [])
        return len(entries), entries

    def get_entries_for_keyval(self, keyval):
        entries = self.by_val.get(keyval, [])
        return len(entries), entries


def abnt2_map():
    # No ABNT2 a TLDE (49) produz apóstrofo; grave está no nível 3 da tecla 34.
    return FakeKeymap(
        by_code={49: [key(49, Gdk.KEY_apostrophe), key(49, Gdk.KEY_quoteleft)]},
        by_val={
            Gdk.KEY_grave: [key(34, Gdk.KEY_grave, level=3)],
            Gdk.KEY_asciitilde: [key(48, Gdk.KEY_asciitilde, level=2)],
        },
    )


def us_map():
    return FakeKeymap(
        by_code={49: [key(49, Gdk.KEY_grave), key(49, Gdk.KEY_asciitilde, level=1)]},
        by_val={
            Gdk.KEY_grave: [key(49, Gdk.KEY_grave)],
            Gdk.KEY_asciitilde: [key(49, Gdk.KEY_asciitilde, level=1)],
        },
    )


print("Constantes e convenção de códigos (unitário)")
check(ui.EVDEV_KEY_GRAVE == 41, "evdev KEY_GRAVE = 41")
check(ui.GDK_KEYCODE_OFFSET == 8, "GDK reporta evdev + 8")
check(ui.TLDE_GDK_KEYCODE == 49, "TLDE no GDK = 49 (41 + 8)")

print("Cenários unitários — X11 e Wayland (mapa falso, não sessão real)")
check(ui.tilde_keycode_from_keymap(abnt2_map()) == 49, "X11/ABNT2: tecla física 49")
check(ui.tilde_keycode_from_keymap(abnt2_map()) != 57, "X11/ABNT2: sem deslocamento duplo")
check(ui.tilde_keycode_from_keymap(abnt2_map()) == 49, "Wayland/ABNT2 (unitário): tecla física 49")
check(ui.tilde_keycode_from_keymap(abnt2_map()) != 57, "Wayland/ABNT2 (unitário): sem deslocamento duplo")
check(ui.tilde_keycode_from_keymap(us_map()) == 49, "X11/US: tecla física 49")
check(ui.tilde_keycode_from_keymap(us_map()) == 49, "Wayland/US (unitário): tecla física 49")

print("Mapa indisponível e símbolo ausente no nível inicial (unitário)")
check(ui.tilde_keycode_from_keymap(None) == 49, "sem mapa: usa a convenção 49")
check(ui.tilde_keycode_from_keymap(FakeKeymap()) == 49, "mapa vazio: usa a convenção 49")
fallback = FakeKeymap(fail_code=True, by_val={Gdk.KEY_grave: [key(34, Gdk.KEY_grave, level=3)]})
check(ui.tilde_keycode_from_keymap(fallback) == 34,
      "sem código 49: encontra grave fora do nível 0")
check(ui.tilde_keycode_from_keymap(fallback) != 57, "sem código 49: também não produz 57")

print("Variáveis residuais não alteram o código (unitário + GDK real)")
old = {k: os.environ.get(k) for k in ("WAYLAND_DISPLAY", "XDG_SESSION_TYPE")}
try:
    os.environ["WAYLAND_DISPLAY"] = "wayland-9"
    os.environ["XDG_SESSION_TYPE"] = "x11"
    check(ui.tilde_keycode_from_keymap(abnt2_map()) == 49,
          "WAYLAND_DISPLAY residual não soma 8")
    display = Gdk.Display.get_default()
    if display is None:
        print("  [skip] integração GDK: sem display disponível")
    else:
        check(ui.tilde_hardware_keycode() == 49,
              "GDK/X11 real com variáveis residuais: 49 (integração)")
finally:
    for name, value in old.items():
        if value is None:
            os.environ.pop(name, None)
        else:
            os.environ[name] = value

print("Integração com GDK/X11 real (não é teste de Wayland)")
if Gdk.Display.get_default() is None:
    print("  [skip] sem display GDK")
else:
    code = ui.tilde_hardware_keycode()
    check(code == 49, f"tecla TLDE no GDK/X11 atual = {code}")

print("\nCenários Wayland acima são unitários; nenhum teste em sessão Wayland real foi executado.")
if failures:
    print(f"\n{failures} verificação(ões) falharam")
    sys.exit(1)
print("\nTodos os testes de TLDE passaram")
