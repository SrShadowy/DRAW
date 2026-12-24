#include "log_viewer_dialog.hpp"
#include "../theme/project/log_viewer_modal_theme.hpp"
#include "ui_log_viewer_dialog.h"
#include "../common/ui_text.hpp"
#include <QClipboard>
#include <QGuiApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QFileInfo>
#include <QScrollBar>

namespace Draw {

LogViewerDialog::LogViewerDialog(QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::LogViewerDialog>()) {
    SetupUi();

    refresh_timer_ = new QTimer(this);
    connect(refresh_timer_, &QTimer::timeout, this, &LogViewerDialog::RefreshLogs);
    refresh_timer_->start(300);

    RefreshLogs();
}

LogViewerDialog::~LogViewerDialog() {
    if (refresh_timer_) {
        refresh_timer_->stop();
    }
}

void LogViewerDialog::SetupUi() {
    ThemeProject::LogViewerModalTheme::Apply(this);
    // O layout vive em log_viewer_dialog.ui; aqui ficam as medidas do tema, os níveis (com o LogLevel
    // como dado do item), o caminho do arquivo e as ligações.
    ui_->setupUi(this);
    const auto& modal_m = Theme::Active().metrics.modal;
    ui_->mainLayout->setContentsMargins(
        modal_m.log_margin_px,
        modal_m.log_margin_px,
        modal_m.log_margin_px,
        modal_m.log_margin_px);
    ui_->mainLayout->setSpacing(modal_m.log_spacing_px);
    ui_->topLayout->setSpacing(modal_m.log_spacing_px);

    level_combo_ = ui_->comboLevel;
    level_combo_->addItem(UiText::tr("Debug e Superior"), static_cast<int>(LogLevel::Debug));
    level_combo_->addItem(UiText::tr("Info e Superior"), static_cast<int>(LogLevel::Info));
    level_combo_->addItem(UiText::tr("Avisos e Erros"), static_cast<int>(LogLevel::Warning));
    level_combo_->addItem(UiText::tr("Apenas Erros"), static_cast<int>(LogLevel::Error));
    level_combo_->setCurrentIndex(0);
    connect(level_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &LogViewerDialog::OnFilterChanged);

    search_edit_ = ui_->searchEdit;
    connect(search_edit_, &QLineEdit::textChanged, this, &LogViewerDialog::OnFilterChanged);
    btn_copy_ = ui_->btnCopy;
    connect(btn_copy_, &QPushButton::clicked, this, &LogViewerDialog::CopyToClipboard);
    btn_folder_ = ui_->btnFolder;
    connect(btn_folder_, &QPushButton::clicked, this, &LogViewerDialog::OpenLogFolder);
    btn_clear_ = ui_->btnClear;
    connect(btn_clear_, &QPushButton::clicked, this, &LogViewerDialog::ClearView);

    log_text_ = ui_->logText;

    // Rodapé informativo
    std::string path = Logger::Instance().GetLogFilePath();
    ui_->labelPath->setText(UiText::tr("Arquivo: %1 | Rotação cíclica a cada 5 MB (mantém 3 backups)").arg(QString::fromStdString(path)));
    ui_->labelPath->setStyleSheet(ThemeProject::LogViewerModalTheme::PathLabelStyle());
}

bool LogViewerDialog::MatchesFilter(const LogEntry& entry) const {
    int min_lvl = level_combo_->currentData().toInt();
    if (static_cast<int>(entry.level) < min_lvl) {
        return false;
    }

    QString query = search_edit_->text().trimmed();
    if (!query.isEmpty()) {
        QString tag = QString::fromStdString(entry.tag);
        QString msg = QString::fromStdString(entry.message);
        if (!tag.contains(query, Qt::CaseInsensitive) && !msg.contains(query, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}

void LogViewerDialog::RefreshLogs() {
    auto entries = Logger::Instance().GetRecentEntries();
    if (entries.size() == last_rendered_count_) {
        return; // Nenhum log novo adicionado
    }

    bool is_at_bottom = log_text_->verticalScrollBar()->value() >=
                        (log_text_->verticalScrollBar()->maximum() - 5);

    log_text_->clear();
    for (const auto& entry : entries) {
        if (MatchesFilter(entry)) {
            AppendEntry(entry);
        }
    }

    last_rendered_count_ = entries.size();

    if (is_at_bottom) {
        log_text_->verticalScrollBar()->setValue(log_text_->verticalScrollBar()->maximum());
    }
}

void LogViewerDialog::AppendEntry(const LogEntry& entry) {
    const char* color = "#cbd5e1";
    switch (entry.level) {
        case LogLevel::Trace:   color = "#64748b"; break;
        case LogLevel::Debug:   color = "#38bdf8"; break;
        case LogLevel::Info:    color = "#4ade80"; break;
        case LogLevel::Warning: color = "#facc15"; break;
        case LogLevel::Error:   color = "#f87171"; break;
        case LogLevel::Fatal:   color = "#ef4444"; break;
    }

    auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(entry.timestamp.time_since_epoch()) % 1000;
    std::time_t tt = std::chrono::system_clock::to_time_t(entry.timestamp);
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &tt);
#else
    localtime_r(&tt, &tm_buf);
#endif
    char time_str[32];
    std::snprintf(time_str, sizeof(time_str), "%02d:%02d:%02d.%03d",
                  tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec, static_cast<int>(millis.count()));

    QString line = QString("<span style='color:#64748b;'>[%1]</span> "
                           "<span style='color:%2;font-weight:bold;'>[%3]</span> "
                           "<span style='color:#a855f7;'>[%4]</span> "
                           "<span style='color:#f1f5f9;'>%5</span>")
                       .arg(time_str)
                       .arg(color)
                       .arg(Logger::LevelToString(entry.level))
                       .arg(QString::fromStdString(entry.tag))
                       .arg(QString::fromStdString(entry.message).toHtmlEscaped());

    log_text_->appendHtml(line);
}

void LogViewerDialog::OnFilterChanged() {
    last_rendered_count_ = 0; // Força re-renderização completa com novo filtro
    RefreshLogs();
}

void LogViewerDialog::CopyToClipboard() {
    QGuiApplication::clipboard()->setText(log_text_->toPlainText());
    btn_copy_->setText(UiText::tr("Copiado!"));
    QTimer::singleShot(1500, this, [this]() {
        if (btn_copy_) {
            btn_copy_->setText(UiText::tr("Copiar Logs"));
        }
    });
}

void LogViewerDialog::OpenLogFolder() {
    std::string path = Logger::Instance().GetLogFilePath();
    QFileInfo fi(QString::fromStdString(path));
    QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
}

void LogViewerDialog::ClearView() {
    log_text_->clear();
}

} // namespace Draw
