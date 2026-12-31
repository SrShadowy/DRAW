#include "choice_cards.hpp"

#include <QButtonGroup>
#include <QGridLayout>
#include <QToolButton>

namespace Draw {

namespace {

constexpr int kGapPx = 12;
constexpr int kSidePx = 28;        // borda e folga em volta da figura
constexpr int kNameHeightPx = 46;  // o nome e a folga dele
constexpr char kKeyProperty[] = "choiceKey";

} // namespace

ChoiceCards::ChoiceCards(int columns, const QSize& picture, QWidget* parent)
    : QWidget(parent), columns_(columns), picture_(picture), grid_(new QGridLayout(this)), group_(new QButtonGroup(this)) {
    grid_->setContentsMargins(0, 0, 0, 0);
    grid_->setSpacing(kGapPx);
    grid_->setAlignment(Qt::AlignCenter);
    connect(group_, &QButtonGroup::buttonClicked, this, [this](QAbstractButton* card) {
        emit picked(card->property(kKeyProperty).toString());
    });
}

void ChoiceCards::SetCard(const QString& key, const QString& name, const QIcon& picture) {
    auto* card = findChild<QToolButton*>(key, Qt::FindDirectChildrenOnly);
    if (!card) {
        card = new QToolButton(this);
        card->setObjectName(key);
        card->setProperty(kKeyProperty, key);
        card->setCheckable(true);
        card->setCursor(Qt::PointingHandCursor);
        card->setIconSize(picture_);
        card->setFixedSize(picture_.width() + kSidePx, picture_.height() + kNameHeightPx);
        const int index = static_cast<int>(group_->buttons().size());
        grid_->addWidget(card, index / columns_, index % columns_);
        group_->addButton(card);
    }
    card->setText(name);
    card->setIcon(picture);
    card->setToolButtonStyle(picture.isNull() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextUnderIcon);
}

void ChoiceCards::Select(const QString& key) {
    auto* card = findChild<QToolButton*>(key, Qt::FindDirectChildrenOnly);
    if (card) {
        card->setChecked(true);
    } else if (QAbstractButton* marked = group_->checkedButton()) {
        group_->setExclusive(false);   // num grupo exclusivo não dá para desmarcar o último
        marked->setChecked(false);
        group_->setExclusive(true);
    }
}

QString ChoiceCards::Selected() const {
    const QAbstractButton* card = group_->checkedButton();
    return card ? card->property(kKeyProperty).toString() : QString();
}

} // namespace Draw
