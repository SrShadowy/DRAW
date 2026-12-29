#include "coop_dialogs.hpp"
#include "../../net/coop_protocol.hpp"
#include "../common/ui_text.hpp"

#include <QListWidget>
#include <QPixmap>
#include <algorithm>

namespace Draw {

namespace {
constexpr int kSwatchPx = 12;
} // namespace

QString TruncateUtf8(QString text, size_t max_bytes) {
    while (text.toUtf8().size() > static_cast<qsizetype>(max_bytes)) {
        text.chop(1);
    }
    return text;
}

QColor CoopPeerQColor(uint32_t rgba) {
    constexpr int kChannelShift = 8;
    constexpr uint32_t kChannelMask = 0xFFu;
    return QColor(static_cast<int>((rgba >> (3 * kChannelShift)) & kChannelMask),
                  static_cast<int>((rgba >> (2 * kChannelShift)) & kChannelMask),
                  static_cast<int>((rgba >> kChannelShift) & kChannelMask));
}

QString DefaultCoopNick() {
    QString nick = qEnvironmentVariable("USER");
    if (nick.isEmpty()) {
        nick = qEnvironmentVariable("USERNAME");
    }
    if (nick.isEmpty()) {
        nick = UiText::tr("Artista");
    }
    return TruncateUtf8(nick, Coop::kMaxNickBytes);
}

QIcon CoopPeerSwatch(uint32_t rgba) {
    QPixmap pixmap(kSwatchPx, kSwatchPx);
    pixmap.fill(CoopPeerQColor(rgba));
    return QIcon(pixmap);
}

void FillPeopleList(QListWidget& list, const std::vector<CoopPerson>& people, int min_row_px) {
    list.clear();
    for (const CoopPerson& person : people) {
        const QString text = person.role.isEmpty() ? person.name : person.name + "   " + person.role;
        auto* item = new QListWidgetItem(CoopPeerSwatch(person.color_rgba), text, &list);
        item->setToolTip(text.toHtmlEscaped());   // o apelido vem de outra pessoa
    }
    const int row = std::max({list.sizeHintForRow(0), list.fontMetrics().height(), min_row_px});
    for (int i = 0; i < list.count(); ++i) {
        list.item(i)->setSizeHint(QSize(0, row));
    }
    list.setFixedHeight(row * std::max(1, list.count()) + 2 * list.frameWidth());
}

} // namespace Draw
