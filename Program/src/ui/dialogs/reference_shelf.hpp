#pragma once

#include <QJsonObject>
#include <QString>
#include <vector>

namespace Draw {

// A lista de quadros de referência (as abas) e como a janela estava. Cada quadro é um arquivo próprio
// na mesma pasta; o primeiro continua sendo o board.json de antes, que um DRAW antigo ainda abre.
// Toda mudança já vai para o disco, em segundo plano.
class ReferenceShelf {
public:
    struct Entry {
        QString file;
        QString name;
    };

    // Lê a lista guardada. Sem ela (ou estragada), valem os arquivos de quadro que houver na pasta.
    explicit ReferenceShelf(QString folder);

    [[nodiscard]] const std::vector<Entry>& Boards() const noexcept { return boards_; }   // nunca vazia
    [[nodiscard]] size_t Active() const noexcept { return active_; }
    [[nodiscard]] const QString& Folder() const noexcept { return folder_; }

    void SetActive(size_t index);
    size_t Add();   // entra no fim, com um nome livre; não fica ativo
    void Rename(size_t index, const QString& name);
    void Move(size_t from, size_t to);   // o ativo continua sendo o mesmo quadro
    // Apaga também os arquivos do quadro. O último não sai.
    void Remove(size_t index);

    [[nodiscard]] const QJsonObject& Window() const noexcept { return window_; }
    void SetWindow(const QJsonObject& window);

private:
    void Read();
    void AddUnlisted();
    void Save() const;
    [[nodiscard]] QString FreeName() const;

    QString folder_;
    std::vector<Entry> boards_;
    size_t active_ = 0;
    QJsonObject window_;
};

} // namespace Draw
