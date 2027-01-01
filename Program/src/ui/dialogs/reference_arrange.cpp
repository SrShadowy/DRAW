#include "reference_arrange.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Draw {

namespace {

double AspectOf(const ReferenceBoard& board, size_t index) {
    const QSizeF size = board.At(index).Size();
    return size.width() / size.height();
}

// Só as imagens, como se lê na tela: de cima para baixo e, em cada fileira, da esquerda para a direita.
std::vector<size_t> ReadingOrder(const ReferenceBoard& board) {
    std::vector<size_t> order;
    for (size_t i = 0; i < board.Count(); ++i) {
        if (!board.At(i).IsNote()) {
            order.push_back(i);
        }
    }
    const auto center = [&board](size_t index) { return board.At(index).center; };
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return center(a).y() < center(b).y(); });
    for (auto row = order.begin(); row != order.end();) {
        const double reach = center(*row).y() + board.ItemBounds(*row).height() / 2;
        const auto next = std::find_if(row, order.end(), [&](size_t index) { return center(index).y() >= reach; });
        std::stable_sort(row, next, [&](size_t a, size_t b) { return center(a).x() < center(b).x(); });
        row = next;
    }
    return order;
}

double TotalArea(const ReferenceBoard& board, const std::vector<size_t>& order) {
    double area = 0;
    for (const size_t index : order) {
        const ReferenceItem& item = board.At(index);
        area += item.Size().width() * item.scale * (item.Size().height() * item.scale);
    }
    return area;
}

// Notas e riscos não entram nas fileiras: vão juntos para baixo delas, como estavam entre si.
void PutNotesBelow(ReferenceBoard& board, double top) {
    QRectF all;
    for (size_t i = 0; i < board.Count(); ++i) {
        all = board.At(i).IsNote() ? all.united(board.ItemBounds(i)) : all;
    }
    for (const ReferenceBoard::Scribble& scribble : board.Scribbles()) {
        all = all.united(scribble.points.boundingRect());
    }
    const QPointF delta = QPointF(0, top) - all.topLeft();
    for (size_t i = 0; i < board.Count(); ++i) {
        if (board.At(i).IsNote()) {
            board.Move(i, delta);
        }
    }
    board.MoveScribbles(delta);
}

struct Row {
    size_t first = 0;
    size_t last = 0;      // um depois do fim
    double aspect = 0;    // soma das proporções: largura da fileira quando a altura é 1

    [[nodiscard]] double Gaps() const { return kReferenceArrangeGap * static_cast<double>(last - first - 1); }
};

// Cada fileira fecha quando passa da parte dela; a última leva o que sobrou.
std::vector<Row> SplitRows(const ReferenceBoard& board, const std::vector<size_t>& order, double view_aspect) {
    double total = 0;
    for (const size_t index : order) {
        total += AspectOf(board, index);
    }
    const double count = std::max<double>(1, std::round(std::sqrt(total / view_aspect)));
    std::vector<Row> rows{{}};
    double used = 0;
    for (size_t i = 0; i < order.size(); ++i) {
        const double next = AspectOf(board, order[i]);
        const double number = static_cast<double>(rows.size());
        const bool full = used + next / 2 > total * number / count;
        if (full && number < count && rows.back().last > rows.back().first) {
            rows.push_back({i, i, 0});
        }
        rows.back().last = i + 1;
        rows.back().aspect += next;
        used += next;
    }
    return rows;
}

// A largura em que as imagens ocupam a mesma área de antes: assim arrumar não encolhe nem cresce nada.
// Da soma de (largura - vãos)² / proporção de cada fileira, igualada à área.
double WidthKeepingArea(const std::vector<Row>& rows, double area) {
    double square = 0;
    double linear = 0;
    double rest = -area;
    double narrowest = 0;
    for (const Row& row : rows) {
        const double gaps = row.Gaps();
        square += 1 / row.aspect;
        linear -= 2 * gaps / row.aspect;
        rest += gaps * gaps / row.aspect;
        narrowest = std::max(narrowest, gaps + row.aspect);   // pelo menos 1 px de altura
    }
    const double inside = std::max<double>(0, linear * linear - 4 * square * rest);
    return std::max(narrowest, (std::sqrt(inside) - linear) / (2 * square));
}

} // namespace

void ArrangeReferences(ReferenceBoard& board, double view_aspect) {
    const std::vector<size_t> order = ReadingOrder(board);
    if (order.empty() || view_aspect <= 0) {
        return;
    }
    const std::vector<Row> rows = SplitRows(board, order, view_aspect);
    const double width = WidthKeepingArea(rows, TotalArea(board, order));
    double y = 0;
    for (const Row& row : rows) {
        const double height = (width - row.Gaps()) / row.aspect;
        double x = 0;
        for (size_t i = row.first; i < row.last; ++i) {
            const double shown = AspectOf(board, order[i]) * height;
            const double scale = height / board.At(order[i]).Size().height();
            board.Place(order[i], QPointF(x + shown / 2, y + height / 2), scale, 0);
            x += shown + kReferenceArrangeGap;
        }
        y += height + kReferenceArrangeGap;
    }
    PutNotesBelow(board, y);
}

} // namespace Draw
