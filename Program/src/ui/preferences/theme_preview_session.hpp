#pragma once

#include "../theme/theme_spec.hpp"
#include <QString>
#include <functional>

namespace Draw {

// F16 — pre-visualizacao ao vivo do tema enquanto as Preferencias estao abertas.
//
// Guarda o tema ativo na abertura; Preview() troca o Theme::Active() e reaplica na aplicacao;
// Revert() devolve o original; Commit() grava o tema atual no .theme e o torna o novo original.
// Destruir sem Commit() reverte: nenhuma saida do dialogo (Cancelar, Esc, excecao) deixa o app com
// um tema que nao esta no disco.
class ThemePreviewSession {
public:
    // `refresh` roda depois de cada troca (widgets com estilo proprio, o proprio dialogo...).
    explicit ThemePreviewSession(std::function<void()> refresh = {});
    ~ThemePreviewSession();

    ThemePreviewSession(const ThemePreviewSession&) = delete;
    ThemePreviewSession& operator=(const ThemePreviewSession&) = delete;

    [[nodiscard]] const ThemeSpec& Original() const noexcept { return original_; }
    [[nodiscard]] bool HasChanges() const;

    void Preview(const ThemeSpec& spec);
    void Revert();
    // Sem mudancas nao toca no disco. Falha de gravacao mantem a sessao aberta (devolve false).
    [[nodiscard]] bool Commit(const QString& path, QString* out_error = nullptr);

private:
    void ApplyActive();

    ThemeSpec original_;
    std::function<void()> refresh_;
};

// Igualdade de tema pelo conteudo serializado (ThemeSpec nao tem operator==).
[[nodiscard]] bool SameTheme(const ThemeSpec& a, const ThemeSpec& b);

} // namespace Draw
