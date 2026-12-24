// Avisos de depois de abrir um arquivo: o que estava danificado e o que o DRAW não abre. Saem
// depois de a janela mostrar o documento (evento adiado), um aviso por assunto.
#include "open_warnings.hpp"
#include "../../core/tiles/tile.hpp"
#include "../common/ui_text.hpp"
#include <QMessageBox>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QWidget>

namespace Draw {

namespace {

void WarnAboutDamagedTiles(QWidget& window, const QString& path, uint32_t dropped_tiles) {
    if (dropped_tiles == 0) {
        return;
    }
    QPointer<QWidget> guard(&window);
    const QString message = UiText::tr("O arquivo estava danificado: %1 bloco(s) de %2×%2 px não puderam ser lidos e "
        "ficaram em branco. O restante foi aberto normalmente.\n\n"
        "Para não sobrescrever o original, use \"Salvar como\" com outro nome.\n\n%3")
        .arg(dropped_tiles)
        .arg(Tile::SIZE)
        .arg(path);
    QTimer::singleShot(0, &window, [guard, message]() {
        if (guard) {
            QMessageBox::warning(guard, UiText::tr("Arquivo danificado"), message);
        }
    });
}

// A lista para a mensagem: uma linha por item, com teto (o resto vira "… e mais N").
QString BulletList(const std::vector<std::string>& items) {
    constexpr qsizetype kMaxListedItems = 12;
    QStringList lines;
    for (const std::string& item : items) {
        if (lines.size() == kMaxListedItems) {
            lines << UiText::tr("… e mais %1").arg(static_cast<qsizetype>(items.size()) - kMaxListedItems);
            break;
        }
        lines << "• " + QString::fromStdString(item);
    }
    return lines.join("\n");
}

// O que o arquivo tinha e não deu para ler (.kra e .psd).
void WarnAboutDamagedItems(QWidget& window, const QString& path, const std::vector<std::string>& items) {
    if (items.empty()) {
        return;
    }
    QPointer<QWidget> guard(&window);
    const QString message = UiText::tr("O arquivo estava danificado e isto não pôde ser lido por inteiro:\n\n%1\n\n"
        "O restante foi aberto normalmente. Para não sobrescrever o original, use \"Salvar como\" "
        "com outro nome.\n\n%2")
        .arg(BulletList(items), path);
    QTimer::singleShot(0, &window, [guard, message]() {
        if (guard) {
            QMessageBox::warning(guard, UiText::tr("Arquivo danificado"), message);
        }
    });
}

// Um aviso só, com a lista do que o arquivo tinha e o DRAW não abre (F46c).
void WarnAboutUnsupportedItems(QWidget& window, const QString& path,
                               const std::vector<std::string>& items) {
    if (items.empty()) {
        return;
    }
    QPointer<QWidget> guard(&window);
    const QString message = UiText::tr("O DRAW não abre %1 item(ns) deste arquivo; eles ficaram de fora e o restante foi aberto "
        "normalmente:\n\n%2\n\n"
        "Para não perder esses itens, não salve por cima do original.\n\n%3")
        .arg(items.size())
        .arg(BulletList(items))
        .arg(path);
    QTimer::singleShot(0, &window, [guard, message]() {
        if (guard) {
            QMessageBox::warning(guard, UiText::tr("Arquivo aberto em parte"), message);
        }
    });
}

// O que abriu, mas aparece diferente: modos de mesclagem que o DRAW não tem.
void WarnAboutChangedItems(QWidget& window, const QString& path, const std::vector<std::string>& items) {
    if (items.empty()) {
        return;
    }
    QPointer<QWidget> guard(&window);
    const QString message = UiText::tr("O arquivo abriu, mas as cores podem aparecer diferentes do original nestes itens, "
        "porque o DRAW não tem o mesmo tipo de mesclagem:\n\n%1\n\n"
        "Para guardar o original como está, use \"Salvar como\" com outro nome.\n\n%2")
        .arg(BulletList(items), path);
    QTimer::singleShot(0, &window, [guard, message]() {
        if (guard) {
            QMessageBox::warning(guard, UiText::tr("Mesclagem diferente do original"), message);
        }
    });
}

} // namespace

void WarnAboutOpenedFile(QWidget& window, const QString& path, const DrawLoadReport& report) {
    WarnAboutDamagedTiles(window, path, report.dropped_tiles);
    WarnAboutDamagedItems(window, path, report.damaged_items);
    WarnAboutUnsupportedItems(window, path, report.unsupported_items);
    WarnAboutChangedItems(window, path, report.changed_items);
}

} // namespace Draw
