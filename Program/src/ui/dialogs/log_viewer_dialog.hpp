#pragma once

#include <QDialog>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include "../../core/base/logger.hpp"
#include <memory>

namespace Ui {
class LogViewerDialog;
}

namespace Draw {

class LogViewerDialog : public QDialog {
    Q_OBJECT

public:
    explicit LogViewerDialog(QWidget* parent = nullptr);
    ~LogViewerDialog() override;

private slots:
    void RefreshLogs();
    void OnFilterChanged();
    void CopyToClipboard();
    void OpenLogFolder();
    void ClearView();

private:
    void SetupUi();
    void AppendEntry(const LogEntry& entry);
    bool MatchesFilter(const LogEntry& entry) const;

    std::unique_ptr<Ui::LogViewerDialog> ui_;
    QPlainTextEdit* log_text_ = nullptr;
    QComboBox* level_combo_ = nullptr;
    QLineEdit* search_edit_ = nullptr;
    QPushButton* btn_copy_ = nullptr;
    QPushButton* btn_folder_ = nullptr;
    QPushButton* btn_clear_ = nullptr;

    QTimer* refresh_timer_ = nullptr;
    size_t last_rendered_count_ = 0;
};

} // namespace Draw
