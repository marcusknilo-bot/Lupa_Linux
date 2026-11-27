#pragma once

#include "LupaTypes.h"
#include <array>
#include <functional>
#include <vector>

namespace LupaLinux {

// Camada do modo leitura (equivalente à janela Reading.cs do original, que é
// um formulário "TopMost" semitransparente e por isso é ampliado junto com a
// tela). Todas as coordenadas são em pixels de tela, sem ampliação.
// Ao acrescentar um campo, incluí-lo também em sameReading (MagnifierLinux.cpp).
struct ReadingOverlay {
    bool visible = false;
    float opacity = 0.0f;                 // Form.Opacity (0..0.33)
    float back[3] = {0.0f, 0.0f, 0.0f};   // Form.BackColor (preto, ou branco se cores invertidas)

    // Área da janela Reading: o monitor onde estava o cursor ao ligar (SetWindow)
    int areaX = 0, areaY = 0, areaWidth = 0, areaHeight = 0;

    // FocusPanel: faixa totalmente transparente (TransparencyKey) acima do cursor
    int bandX = 0, bandY = 0, bandWidth = 0, bandHeight = 0;

    // DrawLines: 11 linhas abaixo da faixa, alpha = LineOpacity / 1.25^i
    bool linesVisible = false;
    float linesBaseY = 0.0f;
    int lineHeight = 22;
    int lineOpacity = 128;
    float lineColour[3] = {1.0f, 1.0f, 1.0f};
    bool doubleLines = false;             // linha com 2 px quando ZoomLevel < 1
};

// Interface abstrata do Renderizador da Lupa (equivalente a IMagnifier.cs)
//
// Diferença em relação ao original: no Windows, MagSetFullscreenTransform é
// persistente e o próprio sistema redesenha a tela ampliada. No Linux nós
// somos o compositor da lupa, então render() precisa ser chamado a cada
// quadro pelo UpdateLoop (na mesma thread que chamou initialise()).
class IMagnifier {
public:
    // Monitores em coordenadas da tela virtual (Screen.AllScreens) e o índice
    // do principal. Tipos independentes de X11, para qualquer backend.
    struct Monitors {
        std::vector<Rect2D> rects;
        int primary = 0;
    };

    virtual ~IMagnifier() = default;

    virtual void initialise() = 0;
    virtual void update(float zoomFactor, float x, float y) = 0;
    virtual void updateColour(const std::array<float, 25>& colourArray) = 0;
    virtual void setReadingOverlay(const ReadingOverlay& overlay) = 0;
    virtual void render() = 0;
    virtual void shutdown() = 0;

    // Serviços obrigatórios usados por Camera, Reading e main.cpp.
    // Não existem implementações padrão: um backend que não consegue oferecer
    // um desses serviços deve implementar explicitamente a
    // indisponibilidade, em vez de herdar valores que parecem válidos.
    //
    // Convenção de coordenadas: pixels da tela virtual, origem no canto
    // superior esquerdo, Y crescendo para baixo (mesmo espaço de Camera e
    // Reading). getWidth()/getHeight() devolvem a área útil em pixels.

    // true somente após inicialização real e com o backend operacional.
    virtual bool isReady() const = 0;
    virtual int getWidth() const = 0;
    virtual int getHeight() const = 0;

    // Posição atual do ponteiro em pixels de tela. Não há código de erro:
    // backend que não possa consultá-lo não deve se declarar pronto.
    virtual Point2D queryPointer() = 0;

    // Solicita mover o ponteiro. Onde o compositor não permitir isso, a
    // implementação deve tratar a limitação explicitamente e não fingir
    // que a operação foi realizada.
    virtual void warpPointer(int x, int y) = 0;

    // Snapshot dos monitores. rects vazio significa "não suportado ou
    // desconhecido"; primary é um índice válido em rects (0 se vazio).
    // O backend não deve devolver referências a dados internos mutáveis.
    virtual Monitors queryMonitors() = 0;

    // Callback de mudança de monitores. Os dados são um snapshot e podem
    // chegar na thread do backend; consumidores devem sincronizar o acesso
    // (Camera e Reading já usam mutex).
    virtual void setMonitorsChangedCallback(std::function<void(const Monitors&)> cb) = 0;
};

} // namespace LupaLinux
