#pragma once

#include "../../io/texture_library.hpp"
#include <QDialog>
#include <functional>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace Draw {

// F40d — biblioteca de texturas compartilhadas: importar imagem, nome, tags, miniaturas e remover.
// Opcionalmente entrega a textura escolhida para um pincel (callback "Usar neste pincel").
class TextureLibraryDialog : public QDialog {
    Q_OBJECT

public:
    using UseCallback = std::function<void(const TextureAsset&)>;

    explicit TextureLibraryDialog(QWidget* parent = nullptr, UseCallback on_use = {});

    [[nodiscard]] const std::vector<TextureAsset>& Textures() const noexcept { return textures_; }
    void ImportTextureFile(const QString& path);   // exposto ao teste de UI
    void Reload();

private:
    void RefreshList();
    void LoadSelection();
    void SaveSelection();
    void DeleteSelection();
    void ExportSelection();   // F40f: a textura selecionada em .drawassets
    void ImportInteractive();
    void UseSelection();
    [[nodiscard]] int SelectedIndex() const;
    [[nodiscard]] std::string StoreDirectory() const;

    UseCallback on_use_;
    std::vector<TextureAsset> textures_;
    QListWidget* list_ = nullptr;
    QLineEdit* edit_name_ = nullptr;
    QLineEdit* edit_tags_ = nullptr;
    QPushButton* btn_import_ = nullptr;
    QPushButton* btn_save_ = nullptr;
    QPushButton* btn_delete_ = nullptr;
    QPushButton* btn_export_ = nullptr;
    QPushButton* btn_use_ = nullptr;
    QPushButton* btn_close_ = nullptr;
};

} // namespace Draw
