#pragma once

#include "reference_board.hpp"
#include <QHash>
#include <QPointF>
#include <QString>
#include <QStringList>

namespace Draw {

// Como a janela mostra o quadro (não é a posição de nenhuma imagem).
struct ReferenceView {
    double zoom = 1;
    double rotation_deg = 0;
    QPointF pan;
};

inline const QString kFirstReferenceBoardFile = QStringLiteral("board.json");

// Guarda um quadro de referências entre uma abertura e outra, numa pasta do usuário (nunca no .draw):
// um .json com lugar, escala e giro, e cada imagem num PNG próprio, gravado uma vez só. Grava em
// segundo plano (BackgroundSave).
class ReferenceBoardStore {
public:
    explicit ReferenceBoardStore(QString folder, QString file = kFirstReferenceBoardFile)
        : folder_(std::move(folder)), file_(std::move(file)) {}

    void Post(const ReferenceBoard& board, const ReferenceView& view);
    // Falso se não há quadro guardado. Uma imagem que sumiu ou não abre fica de fora; o arquivo dela não é tocado.
    [[nodiscard]] bool Load(ReferenceBoard& board, ReferenceView& view);

    // Apaga do disco o quadro `file` e as imagens dele, em segundo plano.
    static void Erase(const QString& folder, const QString& file);

private:
    [[nodiscard]] QString FileFor(const QImage& image);

    QString folder_;
    QString file_;
    QHash<qint64, QString> files_;   // QImage::cacheKey -> arquivo, só das imagens que passaram por aqui
    QStringList removed_;            // arquivos daqui cujas imagens saíram do quadro
};

} // namespace Draw
