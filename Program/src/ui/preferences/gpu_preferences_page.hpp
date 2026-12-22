#pragma once

#include "../../io/user_settings_display_io.hpp"
#include "../../io/user_settings_gpu_io.hpp"
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;

namespace Draw {

// Preferências → Placa de vídeo. Tudo que é de GPU num lugar só:
//   - qual placa o DRAW usa (notebook com integrada e dedicada: a automática cai quase sempre na
//     integrada; aqui a pessoa manda o trabalho para a outra);
//   - o que a placa faz (as duas opções BETA da F64: a vista e a pincelada);
//   - o estado de agora (quem está desenhando cada frente, por quê, e o que a placa movimentou).
// Edita uma CÓPIA; o diálogo grava ao confirmar. A troca de placa vale ao reiniciar o DRAW (o
// sistema decide a placa quando o contexto de OpenGL é criado); as duas opções valem na hora.
class GpuPreferencesPage : public QWidget {
    Q_OBJECT

public:
    GpuPreferencesPage(const DisplaySettings& display, const GpuDeviceSettings& device, QWidget* parent = nullptr);

    void SetSettings(const DisplaySettings& display, const GpuDeviceSettings& device);
    [[nodiscard]] DisplaySettings EditedDisplay() const;
    [[nodiscard]] GpuDeviceSettings EditedDevice() const;

    [[nodiscard]] QComboBox* DeviceCombo() const noexcept { return device_combo_; }
    [[nodiscard]] QCheckBox* ViewCheck() const noexcept { return view_check_; }
    [[nodiscard]] QCheckBox* StampCheck() const noexcept { return stamp_check_; }
    [[nodiscard]] QLabel* DeviceNote() const noexcept { return device_note_; }
    [[nodiscard]] QLabel* StatusLabel() const noexcept { return status_label_; }
    // Relê o estado da placa e o aviso de reinício (o temporizador chama enquanto a página aparece).
    void RefreshStatus();

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void FillDevices(const QString& selected_id);

    QComboBox* device_combo_ = nullptr;
    QLabel* device_note_ = nullptr;
    QCheckBox* view_check_ = nullptr;
    QCheckBox* stamp_check_ = nullptr;
    QLabel* status_label_ = nullptr;
    QTimer refresh_timer_;
};

} // namespace Draw
