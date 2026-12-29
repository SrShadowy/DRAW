#pragma once

#include "../../io/reference_library.hpp"
#include <QDialog>
#include <QImage>
#include <QMimeData>
#include <QString>
#include <functional>
#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace Draw {

// F40e — biblioteca de referências: caminho + miniatura, nome, tags, busca e arrasto para o
// quadro ou para o canvas (via URL local). Caminho sumido mostra a miniatura e um aviso.
class ReferenceLibraryDialog : public QDialog {
    Q_OBJECT

public:
    using OpenCallback = std::function<void(const QImage&)>;

    ReferenceLibraryDialog(const QString& references_dir, OpenCallback on_open,
                           QWidget* parent = nullptr);

    [[nodiscard]] const std::vector<ReferenceAsset>& Assets() const noexcept { return assets_; }
    [[nodiscard]] int SelectedIndex() const noexcept;
    void Reload();
    void ImportPath(const QString& path);
    // Payload do arrasto da entrada escolhida (URL local quando o arquivo ainda existe).
    [[nodiscard]] QMimeData* CreateDragMime() const;

private:
    void RefreshList();
    void FillTagFilter();
    void LoadSelection();
    void SaveSelection();
    void DeleteSelection();
    void ImportInteractive();
    void OpenSelection();
    [[nodiscard]] QString StoreDirectory() const { return references_dir_; }
    [[nodiscard]] bool FilterMatches(const ReferenceAsset& asset) const;
    [[nodiscard]] bool PathExists(const ReferenceAsset& asset) const;
    [[nodiscard]] QImage ThumbnailImage(const ReferenceAsset& asset) const;

    QString references_dir_;
    OpenCallback on_open_;
    std::vector<ReferenceAsset> assets_;
    QLineEdit* search_ = nullptr;
    QComboBox* tag_filter_ = nullptr;
    QListWidget* list_ = nullptr;
    QLineEdit* edit_name_ = nullptr;
    QLineEdit* edit_tags_ = nullptr;
    QLabel* warning_label_ = nullptr;
    QPushButton* btn_import_ = nullptr;
    QPushButton* btn_save_ = nullptr;
    QPushButton* btn_delete_ = nullptr;
    QPushButton* btn_open_ = nullptr;
    QPushButton* btn_close_ = nullptr;
};

} // namespace Draw
