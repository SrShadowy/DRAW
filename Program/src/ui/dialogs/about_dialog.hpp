#pragma once

#include <QDialog>
#include <QString>

namespace Ui {
class AboutDialog;
}

namespace Draw {

class AboutDialog : public QDialog {
    Q_OBJECT
public:
    enum class DialogType {
        Program,
        Sumi,
        Credits
    };

    explicit AboutDialog(DialogType type, QWidget* parent = nullptr);
    ~AboutDialog() override;

    static void ShowProgramAbout(QWidget* parent = nullptr);
    static void ShowSumiAbout(QWidget* parent = nullptr);
    static void ShowCredits(QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;   // cliques na Sumi

private:
    void OnSumiClicked();
    void SetupProgramUi();
    void SetupSumiUi();
    void SetupCreditsUi();
    static QString ResolveMascotPath(const QString& filename);

    Ui::AboutDialog* ui;
    int sumi_clicks_ = 0;
};

} // namespace Draw
