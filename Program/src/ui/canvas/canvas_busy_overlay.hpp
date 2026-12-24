#pragma once

#include "../common/ui_text.hpp"
#include <QWidget>
#include <QString>
#include <QTimer>

namespace Draw {

enum class BusyTone { Info, Warning, Error };
enum class BusySource { General, Coop, AutoShape, Stroke };

// Overlay leve de status e notificação visual no canto superior direito do Canvas
// Exibe spinner animado, anel de progresso com porcentagem ou alerta colorido de rede.
class CanvasBusyOverlay : public QWidget {
    Q_OBJECT

public:
    explicit CanvasBusyOverlay(QWidget* parent = nullptr);
    ~CanvasBusyOverlay() override = default;

    void ShowBusy(const QString& text = UiText::tr("Aplicando..."),
                  BusySource source = BusySource::General);
    void ShowProgress(const QString& text, int percent,
                      BusyTone tone = BusyTone::Info,
                      BusySource source = BusySource::General);
    void ShowNotice(const QString& text,
                    BusyTone tone = BusyTone::Info,
                    int auto_hide_ms = 0,
                    BusySource source = BusySource::General);
    void HideBusy();
    void HideBusyFor(BusySource source);

    [[nodiscard]] bool IsBusy() const noexcept { return is_busy_; }
    [[nodiscard]] const QString& Text() const noexcept { return text_; }
    [[nodiscard]] int SpinnerAngle() const noexcept { return angle_deg_; }
    [[nodiscard]] int ProgressPercent() const noexcept { return progress_percent_; }
    [[nodiscard]] BusyTone Tone() const noexcept { return tone_; }
    [[nodiscard]] BusySource Source() const noexcept { return source_; }

    void UpdatePosition(int parent_width, int parent_height);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void ApplyPresentation(const QString& text, BusyTone tone, bool animate_spinner,
                           int progress_percent, int auto_hide_ms, BusySource source);

    bool is_busy_ = false;
    bool animate_spinner_ = true;
    int progress_percent_ = -1;
    BusyTone tone_ = BusyTone::Info;
    BusySource source_ = BusySource::General;
    QString text_ = UiText::tr("Aplicando...");
    int angle_deg_ = 0;
    QTimer timer_;
    QTimer auto_hide_timer_;
};

} // namespace Draw
