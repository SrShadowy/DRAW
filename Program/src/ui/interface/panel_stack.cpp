#include "panel_stack.hpp"

#include "drag_strip.hpp"
#include "panel_box.hpp"
#include <QBoxLayout>
#include <algorithm>

namespace Draw::Zones {

namespace {

// Painel sem altura mínima própria (lista) ainda precisa mostrar alguma coisa.
constexpr int kMinPanelHeightPx = 110;

} // namespace

PanelStack::PanelStack(QBoxLayout& layout, QWidget& content, bool scrolls, QObject* parent)
    : QObject(parent), layout_(layout), content_(content), scrolls_(scrolls) {}

QWidget* PanelStack::Add(const QString& id, QWidget* content, const InterfaceSpec& spec) {
    if (spec.tabbed.contains(id) && !interrupted_ && !boxes_.empty() && boxes_.back().box) {
        Item& item = boxes_.back();
        item.box->AddPanel(id, content);
        item.least = std::max(item.least, item.box->minimumSizeHint().height());
        item.box->setMinimumHeight(std::max(item.box->minimumHeight(), item.least));
        return item.box;
    }
    auto* box = new PanelBox(&content_);
    connect(box, &PanelBox::gripMade, this, &PanelStack::gripMade);
    connect(box, &PanelBox::floatRequested, this, &PanelStack::floatRequested);
    connect(box, &PanelBox::closeRequested, this, &PanelStack::closeRequested);
    connect(box, &PanelBox::menuRequested, this, &PanelStack::menuRequested);
    box->AddPanel(id, content);
    const int height = std::max(1, spec.panel_heights.value(id, kUnmeasuredHeightPx));
    Item item{box, std::max(kMinPanelHeightPx, box->minimumSizeHint().height()), scrolls_ && spec.firm_heights.contains(id)};
    box->setMinimumHeight(item.firm ? std::max(item.least, height) : item.least);
    if (!interrupted_ && !boxes_.empty() && boxes_.back().box) {
        auto* strip = new DragStrip(Qt::Vertical, &content_);
        strip->setFixedHeight(kDragStripPx);
        layout_.addWidget(strip);
        AddStrip(*boxes_.back().box, *strip);
    }
    layout_.addWidget(box, height);
    boxes_.push_back(item);
    interrupted_ = false;
    box->show();
    return box;
}

void PanelStack::AddStrip(PanelBox& above, DragStrip& strip) {
    connect(&strip, &DragStrip::started, this, [this]() {
        start_heights_.clear();
        for (const Item& item : boxes_) {
            start_heights_.push_back(item.box ? item.box->height() : 0);
        }
    });
    connect(&strip, &DragStrip::dragged, this, [this, &above](int delta) { Share(above, delta); });
    connect(&strip, &DragStrip::finished, this, [this]() { emit heightsChanged(Heights()); });
}

// Um lado cresce e o outro cede, começando pelo vizinho e seguindo para longe conforme cada um chega
// ao mínimo dele. Puxando para baixo sem ninguém mais para ceder, o painel cresce e a coluna rola.
void PanelStack::Share(const PanelBox& above, int delta) {
    const auto found = std::find_if(boxes_.begin(), boxes_.end(), [&above](const Item& item) { return item.box == &above; });
    const int edge = static_cast<int>(found - boxes_.begin());
    if (start_heights_.size() != boxes_.size() || edge + 1 >= static_cast<int>(boxes_.size())) {
        return;
    }
    std::vector<int> heights = start_heights_;
    const int step = delta > 0 ? 1 : -1;
    const int grows = delta > 0 ? edge : edge + 1;
    int wanted = std::abs(delta);
    for (int i = grows + step; i >= 0 && i < static_cast<int>(boxes_.size()) && wanted > 0; i += step) {
        const auto index = static_cast<size_t>(i);
        const int given = std::clamp(heights[index] - boxes_[index].least, 0, wanted);
        heights[index] -= given;
        heights[static_cast<size_t>(grows)] += given;
        wanted -= given;
    }
    if (scrolls_ && delta > 0 && wanted > 0) {
        heights[static_cast<size_t>(grows)] += wanted;
        boxes_[static_cast<size_t>(grows)].firm = true;
    }
    ApplyHeights(heights);
}

void PanelStack::ApplyHeights(const std::vector<int>& heights) {
    for (size_t i = 0; i < boxes_.size(); ++i) {
        Item& item = boxes_[i];
        if (!item.box) {
            continue;
        }
        item.firm = item.firm && heights[i] > item.least;   // cedeu tudo: volta a acompanhar os outros
        item.box->setMinimumHeight(item.firm ? heights[i] : item.least);
        layout_.setStretchFactor(item.box.data(), std::max(1, heights[i]));
    }
}

PanelHeights PanelStack::Heights() const {
    PanelHeights heights;
    for (const Item& item : boxes_) {
        for (const QString& id : item.box ? item.box->Panels() : QStringList()) {
            heights.px[id] = item.box->height();
            if (item.firm) {
                heights.firm.insert(id);
            }
        }
    }
    return heights;
}

void PanelStack::Interrupt() {
    interrupted_ = true;
}

void PanelStack::Clear() {
    boxes_.clear();
    start_heights_.clear();
    interrupted_ = true;
}

} // namespace Draw::Zones
