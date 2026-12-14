#ifndef REFERENCE_WINDOW_IO_HPP
#define REFERENCE_WINDOW_IO_HPP

#include <QFileInfo>
#include <QImage>
#include <QMimeData>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace ReferenceWindowIo {

// Extensões aceitas por Abrir/colar/arrastar; uma só lista para as três entradas.
inline const QStringList& ImageExtensions() {
    static const QStringList kExtensions = {"png", "jpg", "jpeg", "bmp", "ppm",
                                             "webp", "gif", "kra", "ora"};
    return kExtensions;
}

inline bool LooksLikeImageFile(const QString& path) {
    return ImageExtensions().contains(QFileInfo(path).suffix().toLower());
}

inline bool CanAccept(const QMimeData* mime) {
    if (!mime) {
        return false;
    }
    if (mime->hasImage()) {
        return true;
    }
    if (!mime->hasUrls()) {
        return false;
    }
    for (const QUrl& url : mime->urls()) {
        if (url.isLocalFile() && LooksLikeImageFile(url.toLocalFile())) {
            return true;
        }
    }
    return false;
}

// Abre PNG/JPG/... ou extrai a imagem achatada embutida num .kra/.ora.
[[nodiscard]] QImage LoadImageFile(const QString& path);

} // namespace ReferenceWindowIo

#endif // REFERENCE_WINDOW_IO_HPP
