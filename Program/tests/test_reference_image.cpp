// F29/F60 — janela de referencias: quadro com varias imagens, navegacao, zoom/giro e conta-gotas.
// Nao ha Canvas envolvido: abrir/fechar a janela nao pode mudar camadas, historico ou exportacao.
#include "../src/core/base/types.hpp"
#include "../src/io/background_save.hpp"
#include "../src/ui/dialogs/reference_board.hpp"
#include "../src/ui/dialogs/reference_window.h"
#include "../src/ui/dialogs/reference_window_io.hpp"
#include <QApplication>
#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QImage>
#include <QList>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointF>
#include <QRectF>
#include <QTemporaryDir>
#include <QUrl>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>
#include <zlib.h>

using namespace Draw;

namespace {

constexpr double kEpsilon = 1e-9;

bool NearlyEqual(double a, double b) {
    return std::abs(a - b) < kEpsilon;
}

bool NearlyEqual(QPointF a, QPointF b) {
    return NearlyEqual(a.x(), b.x()) && NearlyEqual(a.y(), b.y());
}

void AppendLe16(QByteArray& out, uint16_t value) {
    out.append(static_cast<char>(value & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
}

void AppendLe32(QByteArray& out, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out.append(static_cast<char>((value >> (8 * i)) & 0xFF));
    }
}

// Zip mínimo (método "stored", uma entrada): imita o mergedimage.png de um .kra/.ora.
bool WriteStoredZip(const QString& path, const QByteArray& name, const QByteArray& data) {
    const uint32_t crc = static_cast<uint32_t>(crc32(
        0L, reinterpret_cast<const Bytef*>(data.constData()), static_cast<uInt>(data.size())));
    QByteArray out;
    AppendLe32(out, 0x04034b50u);
    AppendLe16(out, 20);
    AppendLe16(out, 0);
    AppendLe16(out, 0);   // comprimido com "stored"
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe32(out, crc);
    AppendLe32(out, static_cast<uint32_t>(data.size()));
    AppendLe32(out, static_cast<uint32_t>(data.size()));
    AppendLe16(out, static_cast<uint16_t>(name.size()));
    AppendLe16(out, 0);
    out.append(name);
    out.append(data);
    const uint32_t cd_offset = static_cast<uint32_t>(out.size());

    AppendLe32(out, 0x02014b50u);
    AppendLe16(out, 20);
    AppendLe16(out, 20);
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe32(out, crc);
    AppendLe32(out, static_cast<uint32_t>(data.size()));
    AppendLe32(out, static_cast<uint32_t>(data.size()));
    AppendLe16(out, static_cast<uint16_t>(name.size()));
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe32(out, 0);
    AppendLe32(out, 0);
    out.append(name);
    const uint32_t cd_size = static_cast<uint32_t>(out.size()) - cd_offset;

    AppendLe32(out, 0x06054b50u);
    AppendLe16(out, 0);
    AppendLe16(out, 0);
    AppendLe16(out, 1);
    AppendLe16(out, 1);
    AppendLe32(out, cd_size);
    AppendLe32(out, cd_offset);
    AppendLe16(out, 0);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    return file.write(out) == out.size();
}

QImage SolidImage(int w, int h, const QColor &color) {
    QImage image(w, h, QImage::Format_ARGB32);
    image.fill(color);
    return image;
}

// Imagem pequena com um unico pixel opaco no centro (2,2); o resto transparente.
QImage CenterPixelImage(const QColor &color) {
    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    image.setPixelColor(2, 2, color);
    return image;
}

void TestReferenceWindow() {
    std::cout << "[1] imagem sintetica: zoom/giro e conta-gotas na posicao certa..." << std::endl;
    reference_window window;
    window.resize(400, 320);
    window.show();
    QApplication::processEvents();   // o layout do .ui precisa aplicar a geometria
    assert(!window.HasImage());

    const QImage image = CenterPixelImage(QColor(12, 200, 90, 255));
    window.SetImage(image);
    assert(window.HasImage());
    assert(window.ImageCount() == 1);
    assert(window.Zoom() == 1.0);
    assert(window.RotationDegrees() == 0.0);

    bool picked = false;
    Color32 got;
    QObject::connect(&window, &reference_window::colorPicked, &window,
                     [&picked, &got](Color32 c) { picked = true; got = c; });

    // Imagem 4x4 centralizada na area de imagem: o centro do pixel (2,2) fica meio pixel
    // a direita e meio pixel abaixo do centro dessa area (zoom 1, sem rotacao).
    const QRect area = window.ImageArea();
    const QPointF center(static_cast<double>(area.width()) * 0.5,
                         static_cast<double>(area.height()) * 0.5);
    window.PickColorAt(center + QPointF(0.5, 0.5));
    assert(picked);
    assert(got == Color32(12, 200, 90, 255));

    // Fora da imagem nao emite cor (o estado anterior permanece).
    picked = false;
    window.PickColorAt(QPointF(0, 0));
    assert(!picked);

    window.SetZoom(100.0);
    assert(window.Zoom() == reference_window::kMaxZoom);
    window.SetZoom(0.001);
    assert(window.Zoom() == reference_window::kMinZoom);
    window.SetZoom(1.0);
    window.SetRotationDegrees(370.0);
    assert(std::abs(window.RotationDegrees() - 10.0) < 1e-9);
    window.SetPickMode(true);
    assert(window.IsPickMode());

    bool closed = false;
    QObject::connect(&window, &reference_window::windowClosed, &window, [&closed]() { closed = true; });
    window.close();
    assert(closed);
}

void TestBoardModel() {
    std::cout << "[2] modelo do quadro: varias imagens, frente, escala, giro, cor e limites..." << std::endl;
    ReferenceBoard board;
    assert(board.Empty());
    assert(!board.Add(QImage(), QPointF()).has_value());

    const QImage red = CenterPixelImage(QColor(200, 20, 20, 255));
    const QImage blue = CenterPixelImage(QColor(20, 20, 200, 255));
    const auto a = board.Add(red, QPointF(0.0, 0.0));
    const auto b = board.Add(blue, QPointF(0.0, 0.0));
    assert(a && b);
    assert(board.Count() == 2);

    // Duas imagens sobrepostas: a ultima adicionada fica na frente.
    assert(board.HitTest(QPointF(0.0, 0.0)) == 1);
    assert(board.ColorAt(QPointF(0.0, 0.0)) == QColor(20, 20, 200, 255));

    // Trazer a primeira para a frente muda quem cobre o ponto.
    assert(board.BringToFront(0) == 1);
    assert(board.HitTest(QPointF(0.0, 0.0)) == 1);
    assert(board.ColorAt(QPointF(0.0, 0.0)) == QColor(200, 20, 20, 255));

    // Fora de qualquer imagem: sem acerto e cor invalida.
    assert(board.HitTest(QPointF(50.0, 50.0)) == -1);
    assert(!board.ColorAt(QPointF(50.0, 50.0)).isValid());

    // Escala ancorada: o ponto sob a ancora fica na mesma coordenada local da imagem.
    const QPointF anchor(1.0, 1.0);
    const QPointF local_before =
        RotateReferencePoint(-board.At(0).rotation_deg, anchor - board.At(0).center) /
        board.At(0).scale;
    board.Scale(0, 2.0, anchor);
    const QPointF local_after =
        RotateReferencePoint(-board.At(0).rotation_deg, anchor - board.At(0).center) /
        board.At(0).scale;
    assert(NearlyEqual(local_before, local_after));
    assert(NearlyEqual(board.At(0).center, QPointF(-1.0, -1.0)));

    // Giro por item: uma imagem 8x4 deixa de conter (3,0) e passa a conter (0,3) a 90 graus.
    const QImage wide = SolidImage(8, 4, QColor(10, 10, 10, 255));
    board.Remove(1);
    board.Remove(0);
    const auto wide_index = board.Add(wide, QPointF(0.0, 0.0));
    assert(wide_index.has_value() && *wide_index == 0);
    assert(board.HitTest(QPointF(3.0, 0.0)) == 0);
    assert(board.HitTest(QPointF(0.0, 3.0)) == -1);
    board.Rotate(0, 90.0);
    assert(NearlyEqual(board.At(0).rotation_deg, 90.0));
    assert(board.HitTest(QPointF(3.0, 0.0)) == -1);
    assert(board.HitTest(QPointF(0.0, 3.0)) == 0);

    const QRectF bounds = board.Bounds();
    assert(NearlyEqual(bounds.width(), 4.0));
    assert(NearlyEqual(bounds.height(), 8.0));
    assert(NearlyEqual(bounds.center(), QPointF(0.0, 0.0)));
}

void TestMultipleImagesAndPicking() {
    std::cout << "[3] janela: adicionar/mover/remover e pegar a cor da imagem de cima..." << std::endl;
    reference_window window;
    window.resize(400, 320);
    window.show();
    QApplication::processEvents();

    window.SetImage(CenterPixelImage(QColor(12, 200, 90, 255)));
    assert(window.ImageCount() == 1);

    const QImage top = CenterPixelImage(QColor(200, 20, 20, 255));
    window.AddImage(top);
    assert(window.ImageCount() == 2);
    assert(window.SelectedIndex() == 1);

    // A segunda cai deslocada: centraliza sobre a primeira para sobrepor de proposito.
    const QPointF delta = window.Board().At(0).center - window.Board().At(1).center;
    assert(!NearlyEqual(delta, QPointF(0.0, 0.0)));
    window.MoveImage(1, delta);
    assert(NearlyEqual(window.Board().At(1).center, window.Board().At(0).center));

    Color32 got;
    bool picked = false;
    QObject::connect(&window, &reference_window::colorPicked, &window,
                     [&picked, &got](Color32 c) { picked = true; got = c; });

    const QPointF probe = window.ViewPointOf(window.Board().At(0).center);
    window.PickColorAt(probe);
    assert(picked);
    assert(got == Color32(200, 20, 20, 255));   // imagem de cima

    window.SelectImage(0);   // traz a primeira para a frente
    assert(window.SelectedIndex() == 1);   // indice final apos ir para o topo
    picked = false;
    window.PickColorAt(probe);
    assert(picked);
    assert(got == Color32(12, 200, 90, 255));

    window.RemoveSelectedImage();
    assert(window.ImageCount() == 1);
    assert(window.SelectedIndex() < 0);

    // SetImage nulo limpa o quadro.
    window.SetImage(QImage());
    assert(!window.HasImage());
    assert(window.ImageCount() == 0);
}

void TestNavigation() {
    std::cout << "[4] janela: zoom no cursor, ajustar, 100%, panorama e lote..." << std::endl;
    reference_window window;
    window.resize(480, 360);
    window.show();
    QApplication::processEvents();

    window.SetImage(SolidImage(80, 60, QColor(40, 40, 40, 255)));
    window.SetZoom(1.0);
    window.SetPan(QPointF(7.0, -5.0));
    window.SetRotationDegrees(30.0);

    // Zoom no cursor: o ponto do quadro sob o cursor nao se mexe.
    const QPointF cursor(140.0, 110.0);
    const QPointF before = window.BoardPointAt(cursor);
    window.ZoomAt(cursor, 2.0);
    const QPointF after = window.BoardPointAt(cursor);
    assert(NearlyEqual(before, after));
    assert(window.Zoom() > 1.0);

    // BoardPointAt e ViewPointOf sao inversos.
    const QPointF sample(12.0, -8.0);
    assert(NearlyEqual(window.BoardPointAt(window.ViewPointOf(sample)), sample));

    // Lote: entra em fila e Ajustar mostra todas as imagens dentro da area.
    window.SetImage(QImage());
    QList<QImage> batch;
    batch << SolidImage(120, 90, QColor(60, 0, 0, 255))
          << SolidImage(60, 60, QColor(0, 60, 0, 255))
          << SolidImage(90, 40, QColor(0, 0, 60, 255));
    window.AddImages(batch);
    QApplication::processEvents();
    assert(window.ImageCount() == 3);

    const QRect area = window.ImageArea();
    const QRectF shown(0.0, 0.0, static_cast<double>(area.width()),
                       static_cast<double>(area.height()));
    for (size_t i = 0; i < window.Board().Count(); ++i) {
        const ReferenceBoard::Item& item = window.Board().At(i);
        const double half_w = static_cast<double>(item.image.width()) * 0.5 * item.scale;
        const double half_h = static_cast<double>(item.image.height()) * 0.5 * item.scale;
        const QPointF corners[4] = {
            QPointF(-half_w, -half_h), QPointF(half_w, -half_h),
            QPointF(half_w, half_h),   QPointF(-half_w, half_h)
        };
        for (const QPointF& corner : corners) {
            const QPointF board_corner =
                item.center + RotateReferencePoint(item.rotation_deg, corner);
            assert(shown.contains(window.ViewPointOf(board_corner)));
        }
    }

    // 100% deixa o zoom em 1 e centraliza o quadro.
    window.ResetViewToActualSize();
    assert(window.Zoom() == 1.0);

    // Ajustar com quadro vazio nao quebra.
    window.SetImage(QImage());
    window.FitToView();
    assert(window.Zoom() == 1.0);
}

void TestArchiveFormats() {
    std::cout << "[5] .kra/.ora: extrai a imagem achatada e o arrastar aceita..." << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("reference.kra"));

    QImage source(5, 3, QImage::Format_ARGB32);
    source.fill(QColor(30, 120, 210, 255));
    source.setPixelColor(1, 1, QColor(210, 30, 30, 255));
    QByteArray png;
    QBuffer buffer(&png);
    assert(buffer.open(QIODevice::WriteOnly));
    assert(source.save(&buffer, "PNG"));
    buffer.close();
    assert(WriteStoredZip(path, QByteArrayLiteral("mergedimage.png"), png));

    const QImage loaded = ReferenceWindowIo::LoadImageFile(path);
    assert(!loaded.isNull());
    assert(loaded.size() == source.size());
    assert(loaded.pixelColor(1, 1) == QColor(210, 30, 30, 255));

    reference_window window;
    window.resize(400, 320);
    window.show();
    QApplication::processEvents();
    window.AddImage(loaded);
    assert(window.ImageCount() == 1);

    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path)});
    assert(ReferenceWindowIo::CanAccept(&mime));
}

void TestDragInsideBoard() {
    std::cout << "[6] arrastar uma imagem dentro do quadro move a imagem..." << std::endl;
    reference_window window;
    window.resize(400, 320);
    window.show();
    QApplication::processEvents();
    window.SetImage(SolidImage(24, 24, QColor(70, 140, 200, 255)));
    QApplication::processEvents();

    QWidget *view = window.findChild<QWidget *>(QStringLiteral("imageView"));
    assert(view);
    const QPointF center = window.ViewPointOf(window.Board().At(0).center);
    const QPointF before = window.Board().At(0).center;

    const auto send = [view](QEvent::Type type, const QPointF &pos, Qt::MouseButton button,
                             Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, view->mapToGlobal(pos.toPoint()), button, buttons,
                          Qt::NoModifier);
        QApplication::sendEvent(view, &event);
    };
    send(QEvent::MouseButtonPress, center, Qt::LeftButton, Qt::LeftButton);
    const QPointF target = center + QPointF(40.0, 25.0);
    send(QEvent::MouseMove, target, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, target, Qt::LeftButton, Qt::NoButton);

    const QPointF moved = window.Board().At(0).center - before;
    assert(NearlyEqual(moved, QPointF(40.0, 25.0)));
}

void TestDropFiles() {
    std::cout << "[7] arrastar arquivos para dentro: entram onde foram soltos..." << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString first = dir.filePath(QStringLiteral("um.png"));
    const QString second = dir.filePath(QStringLiteral("dois.PNG"));
    const QString text = dir.filePath(QStringLiteral("notas.txt"));
    assert(SolidImage(24, 24, QColor(70, 140, 200, 255)).save(first, "PNG"));
    assert(SolidImage(30, 20, QColor(200, 40, 40, 255)).save(second, "PNG"));
    QFile notes(text);
    assert(notes.open(QIODevice::WriteOnly) && notes.write("nada") == 4);
    notes.close();

    reference_window window;
    window.resize(400, 320);
    window.show();
    QApplication::processEvents();
    QWidget* view = window.findChild<QWidget*>(QStringLiteral("imageView"));
    assert(view);
    // Como o Qt entrega: entra, anda e solta. Devolve se o soltar foi aceito.
    const auto drop = [](QWidget* target, const QMimeData& mime, const QPoint& pos) {
        QDragEnterEvent enter(pos, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        enter.ignore();
        QApplication::sendEvent(target, &enter);
        if (!enter.isAccepted()) {
            return false;
        }
        QDropEvent event(pos, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &event);
        return event.isAccepted();
    };

    QMimeData only_text;
    only_text.setUrls({QUrl::fromLocalFile(text)});
    assert(!drop(view, only_text, QPoint(50, 50)) && window.ImageCount() == 0);

    QMimeData one;
    one.setUrls({QUrl::fromLocalFile(first)});
    const QPoint spot(90, 70);
    assert(drop(view, one, spot) && window.ImageCount() == 1);
    assert(NearlyEqual(window.ViewPointOf(window.Board().At(0).center), QPointF(spot)));

    // Na moldura da janela (fora da área da imagem) também vale, no ponto do ponteiro.
    const QPoint in_window = view->mapTo(&window, QPoint(200, 150));
    assert(drop(&window, one, in_window) && window.ImageCount() == 2);
    assert(NearlyEqual(window.ViewPointOf(window.Board().At(1).center), QPointF(200, 150)));

    // Anuncia uma imagem vazia junto com o arquivo: vale o arquivo.
    QMimeData hollow;
    hollow.setImageData(QImage());
    hollow.setUrls({QUrl::fromLocalFile(second)});
    assert(hollow.hasImage());
    assert(drop(view, hollow, spot) && window.ImageCount() == 3);
    assert(window.Board().At(2).image.size() == QSize(30, 20));

    // Vários de uma vez, com um arquivo que não é imagem no meio.
    QMimeData many;
    many.setUrls({QUrl::fromLocalFile(first), QUrl::fromLocalFile(text), QUrl::fromLocalFile(second)});
    assert(drop(view, many, spot) && window.ImageCount() == 5);
}

// O quadro volta igual numa janela nova; imagem fechada sai do disco; imagem sumida não derruba o resto.
void TestBoardIsKept() {
    std::cout << "[8] o quadro guardado volta: lugar, escala, giro, vista e pixels..." << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString folder = dir.filePath("references");
    const auto png_count = [&folder] { return QDir(folder).entryList({"*.png"}).size(); };
    const QImage first = SolidImage(20, 10, QColor(200, 30, 40, 255));
    const QImage second = SolidImage(12, 16, QColor(10, 90, 220, 128));
    {
        reference_window window;
        window.KeepBoardIn(folder);
        assert(!window.HasImage());
        window.AddImage(first, QPointF(-30, 5));
        window.AddImage(second, QPointF(44, -7));
        window.ScaleImage(1, 2.5);
        window.RotateImage(0, 35);
        window.SetZoom(3);
        window.SetRotationDegrees(-20);
        window.SetPan(QPointF(11, 13));
    }   // fechar com a gravação ainda na espera também guarda
    {
        reference_window window;
        window.KeepBoardIn(folder);
        assert(window.ImageCount() == 2);
        const auto& back = window.Board();
        assert(NearlyEqual(back.At(0).center, QPointF(-30, 5)) && NearlyEqual(back.At(1).center, QPointF(44, -7)));
        assert(NearlyEqual(back.At(1).scale, 2.5) && NearlyEqual(back.At(0).rotation_deg, 35));
        assert(NearlyEqual(window.Zoom(), 3) && NearlyEqual(window.RotationDegrees(), -20));
        assert(NearlyEqual(window.Pan(), QPointF(11, 13)));
        assert(back.At(0).image.pixelColor(3, 3) == first.pixelColor(3, 3));
        assert(back.At(1).image.pixelColor(3, 3) == second.pixelColor(3, 3));
        BackgroundSave::Shared().Wait();
        assert(png_count() == 2);
        window.SelectImage(0);   // vem para a frente
        window.RemoveSelectedImage();
        window.SaveNow();
        BackgroundSave::Shared().Wait();
        assert(png_count() == 1);
        window.AddImage(first, QPointF());
    }
    BackgroundSave::Shared().Wait();
    const QStringList files = QDir(folder).entryList({"*.png"});
    assert(files.size() == 2);
    assert(QFile::remove(QDir(folder).filePath(files.first())));
    reference_window window;
    window.KeepBoardIn(folder);
    assert(window.ImageCount() == 1);
}

// Como no canvas: a cor aparece enquanto arrasta e só a última é escolhida.
void TestPickWhileDragging() {
    std::cout << "[9] conta-gotas arrastando: mostra ao vivo e escolhe ao soltar..." << std::endl;
    reference_window window;
    window.resize(400, 300);
    window.show();
    QApplication::processEvents();
    window.AddImage(SolidImage(40, 40, QColor(255, 0, 0)), QPointF(-30, 0));
    window.AddImage(SolidImage(40, 40, QColor(0, 0, 255)), QPointF(30, 0));
    window.SetPickMode(true);
    int previews = 0;
    std::vector<Color32> picked;
    QObject::connect(&window, &reference_window::colorPreviewed, &window, [&](Color32) { ++previews; });
    QObject::connect(&window, &reference_window::colorPicked, &window, [&](Color32 c) { picked.push_back(c); });
    auto* view = window.findChild<QWidget*>(QStringLiteral("imageView"));
    const auto send = [&](QEvent::Type type, QPointF board, Qt::MouseButton button, Qt::MouseButtons buttons) {
        const QPointF pos = window.ViewPointOf(board);
        QMouseEvent event(type, pos, view->mapToGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view, &event);
    };
    const QPointF left = window.Board().At(0).center;
    send(QEvent::MouseButtonPress, QPointF(-30, 0), Qt::LeftButton, Qt::LeftButton);
    assert(previews == 1 && picked.empty());
    send(QEvent::MouseMove, QPointF(30, 0), Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseMove, QPointF(0, 100), Qt::NoButton, Qt::LeftButton);   // fora: fica a última
    send(QEvent::MouseButtonRelease, QPointF(0, 100), Qt::LeftButton, Qt::NoButton);
    assert(previews == 2 && picked.size() == 1 && picked[0] == Color32(0, 0, 255, 255));
    assert(NearlyEqual(window.Board().At(0).center, left));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestReferenceWindow();
    TestBoardModel();
    TestMultipleImagesAndPicking();
    TestNavigation();
    TestArchiveFormats();
    TestDragInsideBoard();
    TestDropFiles();
    TestBoardIsKept();
    TestPickWhileDragging();
    std::cout << "[PASS] ReferenceImage: all 9 checks passed." << std::endl;
    return 0;
}
