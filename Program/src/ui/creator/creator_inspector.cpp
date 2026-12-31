#include "creator_inspector.hpp"

#include "../common/ui_text.hpp"
#include "creator_controls.hpp"
#include "creator_look.hpp"
#include "../interface/piece_icons.hpp"
#include "../interface/live_shell.hpp"
#include "../interface/theme_shades.hpp"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {

constexpr double kTightShare = 0.40;
constexpr int kPercent = 100;

QString PieceName(const QString& id) {
    const PieceInfo* info = FindPiece(id);
    return info ? UiText::tr(info->name) : id;
}

QLabel* Text(const QString& text, QWidget* parent, const char* role = "") {
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setProperty("role", role);
    label->setIndent(0);
    return label;
}

struct Needed {
    QStringList any_of;
    Finding::Level level;
    const char* text;
    const char* fix;
};

const std::vector<Needed>& NeededPieces() {
    static const std::vector<Needed> all{
        {{"menub", "menu"}, Finding::Level::Problem, QT_TRANSLATE_NOOP("Draw::UiText", "Não há menu: abrir, exportar e preferências só por atalho."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Pôr o menu")},
        {{"tools"}, Finding::Level::Problem, QT_TRANSLATE_NOOP("Draw::UiText", "Nenhuma ferramenta à vista."), QT_TRANSLATE_NOOP("Draw::UiText", "Pôr ferramentas")},
        {{"cor"}, Finding::Level::Warning, QT_TRANSLATE_NOOP("Draw::UiText", "Não há como trocar de cor na tela."), QT_TRANSLATE_NOOP("Draw::UiText", "Pôr a cor")},
        {{"camadas"}, Finding::Level::Warning, QT_TRANSLATE_NOOP("Draw::UiText", "As camadas não aparecem em lugar nenhum."), QT_TRANSLATE_NOOP("Draw::UiText", "Pôr as camadas")},
        {{"interface"}, Finding::Level::Note, QT_TRANSLATE_NOOP("Draw::UiText", "Sem botão para trocar de interface."), QT_TRANSLATE_NOOP("Draw::UiText", "Pôr o botão")},
    };
    return all;
}

} // namespace

std::vector<Finding> Inspect(Model& model, const LiveShell& shell) {
    std::vector<Finding> found;
    const InterfaceSpec& spec = model.Spec();
    const auto visible = [&](const QString& id) { return spec.Shows(id); };
    for (const Needed& need : NeededPieces()) {
        if (std::none_of(need.any_of.begin(), need.any_of.end(), visible)) {
            const QString id = need.any_of.front();
            found.push_back({need.level, UiText::tr(need.text), UiText::tr(need.fix),
                             [&model, id]() { model.Place(id, model.HomeFor(id)); }});
        }
    }
    for (const ZoneId id : kAllZones) {
        const ZoneSpec& zone = spec.At(id);
        if (!zone.on) {
            continue;
        }
        const QString name = ZoneName(id);
        if (zone.pieces.isEmpty()) {
            found.push_back({Finding::Level::Warning, UiText::tr("%1 está vazia.").arg(name), UiText::tr("Desligar"),
                             [&model, id]() { model.Edit([&](InterfaceSpec& s) { s.At(id).on = false; }); }});
            continue;
        }
        QStringList hidden;
        for (const QString& piece : shell.Frame(id).OverflowPieces()) {
            hidden << PieceName(piece);
        }
        if (!hidden.isEmpty()) {
            found.push_back({Finding::Level::Warning,
                             UiText::tr("%1: não couberam e foram para o botão »: %2.").arg(name, hidden.join(", ")),
                             {}, {}});
        }
        if (const int missing = shell.Frame(id).MissingHeight(); missing > 0) {
            found.push_back({Finding::Level::Warning,
                             UiText::tr("%1 vai rolar: faltam %2 px de altura.").arg(name).arg(missing), {}, {}});
        }
        if (shell.Frame(id).ToolNamesDropped()) {
            found.push_back({Finding::Level::Note,
                             UiText::tr("%1: nesta altura, as ferramentas ficam só com o ícone.").arg(name), {}, {}});
        }
    }
    if (shell.FreeShare() < kTightShare) {
        found.push_back({Finding::Level::Warning,
                         UiText::tr("Sobram só %1% da tela para o desenho.")
                             .arg(std::lround(shell.FreeShare() * kPercent)), {}, {}});
    }
    for (const WeakText& weak : FindWeakText(BuildTheme(spec.theme))) {
        found.push_back({Finding::Level::Problem,
                         UiText::tr("Difícil de ler: %1 (contraste %2).").arg(weak.where)
                             .arg(weak.contrast, 0, 'f', 1), {}, {}});
    }
    std::stable_sort(found.begin(), found.end(),
                     [](const Finding& a, const Finding& b) { return a.level > b.level; });
    return found;
}

CreatorInspector::CreatorInspector(Model& model, LiveShell& shell, QWidget* parent)
    : QWidget(parent), model_(model), shell_(shell) {
    setObjectName(QStringLiteral("creatorInspector"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    scroll_ = new QScrollArea(this);
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll_, 1);
    // Uma vez por volta do laço, depois de a tela ter se montado: a conferência lê o que está lá.
    const auto later = [this]() {
        const auto* dragged = scroll_->widget() ? scroll_->widget()->findChild<QSlider*>("valueSlider") : nullptr;
        if (pending_ || (dragged && dragged->isSliderDown())) {
            return;   // refazer agora tiraria a barra da mão de quem a segura
        }
        pending_ = true;
        QTimer::singleShot(0, this, &CreatorInspector::Rebuild);
    };
    connect(&model, &Model::changed, this, later);
    connect(&model, &Model::selectionChanged, this, later);
    connect(&shell, &LiveShell::laidOut, this, later);
    Rebuild();
}

void CreatorInspector::Rebuild() {
    pending_ = false;
    const auto make_page = [](QWidget* parent) {
        auto* page = new QWidget(parent);
        auto* column = new QVBoxLayout(page);
        column->setContentsMargins(16, 14, 16, 14);
        column->setSpacing(6);
        return column;
    };
    QVBoxLayout* column = make_page(this);
    if (model_.Piece().isEmpty()) {
        AddZone(column);
    } else {
        AddPiece(column);
    }
    column->addStretch(1);
    if (QWidget* old = scroll_->takeWidget()) {
        old->hide();
        old->deleteLater();   // pode ser o dono do botão que pediu a mudança
    }
    scroll_->setWidget(column->parentWidget());

    QVBoxLayout* below = make_page(this);
    AddFindings(below);
    QWidget* page = below->parentWidget();
    Dress(*page, Look::kBar);
    if (findings_) {
        findings_->hide();
        findings_->deleteLater();
    }
    findings_ = page;
    layout()->addWidget(page);
    page->show();
}

void CreatorInspector::AddZone(QVBoxLayout* column) {
    QWidget* page = column->parentWidget();
    const ZoneId id = model_.Zone();
    const ZoneSpec& zone = model_.Spec().At(id);
    column->addWidget(Text(ZoneName(id), page, "title"));
    if (!zone.on) {
        auto* on = new QPushButton(UiText::tr("Ligar esta zona"), page);
        connect(on, &QPushButton::clicked, this, [this, id]() {
            model_.Edit([&](InterfaceSpec& s) { s.At(id).on = true; });
        });
        column->addWidget(on);
        return;
    }
    column->addWidget(MakeModePicker(model_, id, page));
    column->addWidget(Text(ModeHint(zone.mode), page, "hint"));
    const bool bar = IsHorizontal(id);
    column->addWidget(MakeValueRow(model_, bar ? UiText::tr("Altura") : UiText::tr("Largura"),
        bar ? Range{kMinBarPx, kMaxBarPx, " px"} : Range{kMinColumnPx, kMaxColumnPx, " px"},
        [id](const InterfaceSpec& s) { return s.At(id).size; },
        [id](InterfaceSpec& s, int v) { s.At(id).size = v; }, page));
    if (bar && id != ZoneId::Float && zone.mode == ZoneMode::Fixed) {
        column->addWidget(Text(UiText::tr("Ocupa"), page, "heading"));
        auto* reach = new Segmented({UiText::tr("Janela toda"), UiText::tr("Só o meio")}, page);
        reach->SetCurrent(zone.center_only ? 1 : 0);
        connect(reach, &Segmented::picked, this, [this, id](int index) {
            model_.Edit([&](InterfaceSpec& s) { s.At(id).center_only = index == 1; });
        });
        column->addWidget(reach);
    }
    column->addWidget(Text(UiText::tr("Peças, na ordem"), page, "heading"));
    if (zone.pieces.isEmpty()) {
        column->addWidget(Text(UiText::tr("Nenhuma ainda. Arraste da aba Peças."), page, "hint"));
    }
    for (const QString& piece : zone.pieces) {
        auto* line = new QHBoxLayout();
        line->setSpacing(0);
        auto* row = new QPushButton(PieceIcon(piece, QColor(Look::kInk)), QStringLiteral("  ") + PieceName(piece), page);
        row->setProperty("role", "row");
        row->setIconSize(QSize(kPieceIconPx, kPieceIconPx));
        auto* remove = new QToolButton(page);
        remove->setIcon(PieceIcon(QStringLiteral("tirar"), QColor(Look::kInk2)));
        remove->setToolTip(UiText::tr("Tirar %1").arg(PieceName(piece)));
        remove->setAccessibleName(remove->toolTip());
        connect(row, &QPushButton::clicked, this, [this, piece]() { model_.SelectPiece(piece); });
        connect(remove, &QToolButton::clicked, this, [this, piece]() { model_.RemovePiece(piece); });
        line->addWidget(row, 1);
        line->addWidget(remove);
        column->addLayout(line);
    }
}

void CreatorInspector::AddPiece(QVBoxLayout* column) {
    QWidget* page = column->parentWidget();
    const QString id = model_.Piece();
    const PieceInfo* info = FindPiece(id);
    auto* back = new QPushButton(QStringLiteral("‹ ") + ZoneName(model_.Zone()), page);
    connect(back, &QPushButton::clicked, this, [this]() { model_.SelectZone(model_.Zone()); });
    back->setProperty("role", "ghost");
    column->addWidget(back, 0, Qt::AlignLeft);
    column->addWidget(Text(PieceName(id), page, "title"));
    column->addWidget(Text(info ? UiText::tr(info->hint) : QString(), page, "hint"));
    const bool bar = IsHorizontal(model_.Zone());
    auto* order = new QHBoxLayout();
    for (const int step : {-1, 1}) {
        const QString text = bar ? (step < 0 ? UiText::tr("← Antes") : UiText::tr("Depois →"))
                                 : (step < 0 ? UiText::tr("↑ Subir") : UiText::tr("↓ Descer"));
        auto* move = new QPushButton(text, page);
        connect(move, &QPushButton::clicked, this, [this, id, step]() { model_.MoveInZone(id, step); });
        order->addWidget(move);
    }
    column->addLayout(order);
    auto* place = new QComboBox(page);
    place->setAccessibleName(UiText::tr("Zona da peça"));
    for (const ZoneId zone : kAllZones) {
        place->addItem(UiText::tr("Em %1").arg(ZoneName(zone)));
    }
    place->setCurrentIndex(static_cast<int>(model_.Zone()));
    connect(place, &QComboBox::activated, this, [this, id](int index) { model_.Place(id, static_cast<ZoneId>(index)); });
    column->addWidget(place);
    auto* remove = new QPushButton(UiText::tr("Tirar da interface"), page);
    remove->setObjectName(QStringLiteral("removePiece"));
    connect(remove, &QPushButton::clicked, this, [this, id]() { model_.RemovePiece(id); });
    column->addWidget(remove);
}

void CreatorInspector::AddFindings(QVBoxLayout* column) {
    QWidget* page = column->parentWidget();
    const std::vector<Finding> findings = Inspect(model_, shell_);
    auto* top = new QHBoxLayout();
    top->addWidget(Text(UiText::tr("Conferência"), page, "heading"));
    QLabel* count = Text(findings.empty()       ? UiText::tr("Tudo certo")
                         : findings.size() == 1 ? UiText::tr("1 ponto")
                                                : UiText::tr("%1 pontos").arg(findings.size()), page, "hint");
    count->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    top->addWidget(count, 1);
    column->addLayout(top);
    for (const Finding& finding : findings) {
        const char* color = finding.level == Finding::Level::Problem   ? Look::kDanger
                            : finding.level == Finding::Level::Warning ? Look::kWarning
                                                                       : Look::kInk2;
        auto* line = new QHBoxLayout();
        line->addWidget(Text(QStringLiteral("<span style='color:%1'>●</span>").arg(color), page), 0, Qt::AlignTop);
        line->addWidget(Text(finding.text.toHtmlEscaped(), page), 1);
        column->addLayout(line);
        if (finding.fix) {
            auto* fix = new QPushButton(finding.fix_label, page);
            fix->setObjectName(QStringLiteral("fixFinding"));
            // Na volta do laço: o conserto refaz esta lista, com este botão dentro.
            connect(fix, &QPushButton::clicked, this, finding.fix, Qt::QueuedConnection);
            column->addWidget(fix, 0, Qt::AlignLeft);
        }
    }
    const QSize screen = shell_.size();
    column->addWidget(Text(UiText::tr("Tela livre para desenhar: <b style='color:%1'>%2%</b> em %3 × %4.")
                               .arg(Look::kInk).arg(std::lround(shell_.FreeShare() * kPercent))
                               .arg(screen.width()).arg(screen.height()), page, "hint"));
}

} // namespace Draw::Creator
