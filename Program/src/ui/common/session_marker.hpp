#pragma once

#include <QLockFile>
#include <QString>
#include <memory>

namespace Draw {

// Marca, numa pasta, que uma sessão do DRAW está aberta. Quem fecha direito tira a marca; a de um
// processo que morreu fica para trás, e é assim que a abertura seguinte sabe da queda que não deixou
// registro nenhum (o driver encerrou o programa, a máquina desligou). Cada janela tem a sua marca.
class SessionMarker {
public:
    // Verdadeiro se alguma sessão anterior não terminou direito. As marcas dela saem da pasta.
    [[nodiscard]] bool Begin(const QString& folder);
    // Fim normal; o destrutor faz o mesmo.
    void End() { lock_.reset(); }

private:
    std::unique_ptr<QLockFile> lock_;
};

// Guarda `log` como "draw.queda.log" na mesma pasta, no lugar da queda anterior: a troca de logs a
// cada abertura não o apaga. Devolve o caminho, ou vazio se não deu.
[[nodiscard]] QString KeepCrashedLog(const QString& log);

} // namespace Draw
