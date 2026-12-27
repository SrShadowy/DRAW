#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include "../src/ui/theme/fields/button_field.hpp"
#include "../src/ui/theme/fields/dock_field.hpp"
#include "../src/ui/theme/fields/input_field.hpp"
#include "../src/ui/theme/fields/list_field.hpp"
#include "../src/ui/theme/fields/menu_field.hpp"
#include "../src/ui/theme/fields/scrollbar_field.hpp"
#include "../src/ui/theme/fields/slider_field.hpp"
#include "../src/ui/theme/fields/statusbar_field.hpp"
#include "../src/ui/theme/fields/tab_field.hpp"
#include "../src/ui/theme/fields/tooltip_field.hpp"
#include "../src/ui/theme/fields/window_field.hpp"
#include "../src/ui/theme/project/about_modal_theme.hpp"
#include "../src/ui/theme/project/brush_settings_modal_theme.hpp"
#include "../src/ui/theme/project/filter_modal_theme.hpp"
#include "../src/ui/theme/project/layer_panel_theme.hpp"
#include "../src/ui/theme/project/log_viewer_modal_theme.hpp"
#include "../src/ui/theme/project/new_canvas_modal_theme.hpp"
#include "../src/ui/theme/project/tool_panel_theme.hpp"
#include "../src/ui/theme/project/workspace_widgets_theme.hpp"

#include <QApplication>
#include <QDir>
#include <QCheckBox>
#include <QDialog>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMainWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QVector>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void AssertNoUnresolvedPlaceholders(const QString& qss, const char* context) {
    assert(!qss.trimmed().isEmpty());
    const QRegularExpression re(QStringLiteral("%[1-9]"));
    if (re.match(qss).hasMatch()) {
        std::cerr << "ERRO: Placeholder Qt nao substituido em " << context
                  << ": " << qss.toStdString() << std::endl;
        assert(false);
    }
}

void AssertAllGeneratorsClean(const ThemeSpec& spec) {
    AssertNoUnresolvedPlaceholders(Theme::BuildStyleSheet(spec), "Theme::BuildStyleSheet");

    AssertNoUnresolvedPlaceholders(ThemeFields::BuildWindowStyle(spec), "BuildWindowStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildMenuStyle(spec), "BuildMenuStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildContextMenuStyle(spec), "BuildContextMenuStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildDockStyle(spec), "BuildDockStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildButtonStyle(spec), "BuildButtonStyle");
    AssertNoUnresolvedPlaceholders(
        ThemeFields::BuildPrimaryActionButtonStyle(spec, 5, 10, 4), "BuildPrimaryActionButtonStyle");
    AssertNoUnresolvedPlaceholders(
        ThemeFields::BuildSecondaryActionButtonStyle(spec, 5, 10, 4), "BuildSecondaryActionButtonStyle");
    AssertNoUnresolvedPlaceholders(
        ThemeFields::BuildSuccessActionButtonStyle(spec, 5, 10, 4), "BuildSuccessActionButtonStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildInputStyle(spec), "BuildInputStyle");
    assert(ThemeFields::BuildInputStyle(spec).contains(QStringLiteral("QCheckBox::indicator:checked")));
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildGroupBoxStyle(spec), "BuildGroupBoxStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildSliderStyle(spec), "BuildSliderStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildFilterSliderStyle(spec), "BuildFilterSliderStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildTabStyle(spec), "BuildTabStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildCompactTabStyle(spec), "BuildCompactTabStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildStatusBarStyle(spec), "BuildStatusBarStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildScrollBarStyle(spec), "BuildScrollBarStyle");
    AssertNoUnresolvedPlaceholders(
        ThemeFields::BuildCompactVerticalScrollBarStyle(spec), "BuildCompactVerticalScrollBarStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildListStyle(spec), "BuildListStyle");
    AssertNoUnresolvedPlaceholders(ThemeFields::BuildTooltipStyle(spec), "BuildTooltipStyle");

    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::BuildDialogStyle(spec), "AboutDialogStyle");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::TitleLabelStyle(spec), "AboutTitle");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::HeroNameLabelStyle(spec), "AboutHero");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::SubtitleLabelStyle(spec), "AboutSub");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::VersionLabelStyle(spec), "AboutVer");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::BodyLabelStyle(spec), "AboutBody");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::BioLabelStyle(spec), "AboutBio");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::CreditsLabelStyle(spec), "AboutCredits");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::PreviewFrameStyle(spec), "AboutPreview");
    AssertNoUnresolvedPlaceholders(ThemeProject::AboutModalTheme::NavButtonStyle(spec), "AboutNav");

    AssertNoUnresolvedPlaceholders(ThemeProject::FilterModalTheme::BuildDialogStyle(spec), "FilterDialogStyle");
    assert(ThemeProject::FilterModalTheme::BuildDialogStyle(spec).contains(
        QStringLiteral("QCheckBox::indicator:checked")));
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::BuildDialogStyle(spec), "BrushDialogStyle");
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::TipPreviewStyle(spec), "BrushTipPreview");
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::TipInfoLabelStyle(spec), "BrushTipInfo");
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::ImportButtonStyle(spec), "BrushImport");
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::ResetTipButtonStyle(spec), "BrushReset");
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::ClearTestButtonStyle(spec), "BrushClear");
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::OkButtonStyle(spec), "BrushOk");
    AssertNoUnresolvedPlaceholders(ThemeProject::BrushSettingsModalTheme::CancelButtonStyle(spec), "BrushCancel");

    AssertNoUnresolvedPlaceholders(ThemeProject::LogViewerModalTheme::BuildDialogStyle(spec), "LogDialogStyle");
    AssertNoUnresolvedPlaceholders(ThemeProject::LogViewerModalTheme::PathLabelStyle(spec), "LogPath");
    AssertNoUnresolvedPlaceholders(
        ThemeProject::NewCanvasModalTheme::ColorSwatchButtonStyle(QColor("#FAFAFA"), spec), "NewCanvasSwatch");

    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::PanelTitleStyle(spec), "LayerTitle");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::SearchInputStyle(spec), "LayerSearch");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::LayerListStyle(spec), "LayerList");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::RowStyle(true, true, true, spec), "LayerRowFolderActive");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::RowStyle(false, true, false, spec), "LayerRowSel");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::RowStyle(false, false, false, spec), "LayerRowIdle");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::ColorTagStyle("#E74C3C", spec), "LayerTag");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::MiniIconButtonStyle(true, spec), "LayerMini");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::FoldButtonStyle(spec), "LayerFold");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::ClipButtonStyle(), "LayerClip");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::ThumbnailStyle(spec), "LayerThumb");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::LayerNameStyle(spec), "LayerName");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::LayerSubtitleStyle(spec), "LayerSub");
    AssertNoUnresolvedPlaceholders(
        ThemeProject::LayerPanelTheme::LayerSubtitleHtml("Normal", 80, false, true, spec), "LayerSubHtml");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::ContextMenuStyle(spec), "LayerMenu");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::BlendComboStyle(spec), "LayerCombo");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::OpacityLabelStyle(spec), "LayerOpLbl");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::OpacityValueStyle(spec), "LayerOpVal");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::LockAlphaCheckStyle(spec), "LayerAlpha");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::ClippingCheckStyle(spec), "LayerClipCheck");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::LayerColorToggleStyle(spec), "LayerColToggle");
    AssertNoUnresolvedPlaceholders(ThemeProject::LayerPanelTheme::ColorSwatchStyle(QColor("#112233"), spec), "LayerSwatch");

    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::StripButtonStyle(true, spec), "ToolStripActive");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::StripButtonStyle(false, spec), "ToolStripIdle");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::PaletteHeaderTitleStyle(spec), "PaletteTitle");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::CreateBrushButtonStyle(spec), "CreateBrush");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::BrushGridScrollStyle(spec), "BrushScroll");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::BrushGridContainerStyle(spec), "BrushContainer");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::ContextMenuStyle(spec), "ToolMenu");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::StabilizerLabelStyle(spec), "StabLabel");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::SizePresetButtonStyle(spec), "SizePreset");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::MoveTitleStyle(spec), "MoveTitle");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::MoveDescriptionStyle(spec), "MoveDesc");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::NudgeHeadingStyle(spec), "NudgeHead");
    AssertNoUnresolvedPlaceholders(ThemeProject::ToolPanelTheme::NudgeButtonStyle(spec), "NudgeBtn");

    AssertNoUnresolvedPlaceholders(ThemeProject::WorkspaceWidgetsTheme::SelectionLauncherStyle(spec), "Launcher");
    AssertNoUnresolvedPlaceholders(ThemeProject::WorkspaceWidgetsTheme::LauncherConfirmButtonStyle(spec), "ConfirmBtn");
    AssertNoUnresolvedPlaceholders(ThemeProject::WorkspaceWidgetsTheme::LauncherSkewButtonStyle(true, spec), "SkewActive");
    AssertNoUnresolvedPlaceholders(ThemeProject::WorkspaceWidgetsTheme::CanvasDropMenuStyle(spec), "DropMenu");
    AssertNoUnresolvedPlaceholders(ThemeProject::WorkspaceWidgetsTheme::ColorWheelHexInputStyle(spec), "HexInput");
    AssertNoUnresolvedPlaceholders(ThemeProject::WorkspaceWidgetsTheme::ColorSlidersTabsStyle(spec), "SliderTabs");
    AssertNoUnresolvedPlaceholders(ThemeProject::WorkspaceWidgetsTheme::QuickBarStabilizerLabelStyle(spec), "QuickStab");
}

void WriteRawThemeBytes(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    const bool opened = file.open(QIODevice::WriteOnly | QIODevice::Truncate);
    assert(opened);
    assert(file.write(bytes) == bytes.size());
    file.close();
}

void AssertRejectedPreservesSentinel(const QString& path, const QByteArray& bad_bytes, bool expect_line) {
    ThemeSpec sentinel = ThemePresets::SoftGraphite();
    sentinel.colors.brand.primary = QStringLiteral("#112233");
    sentinel.metrics.button.pad_h_px = 17;
    Theme::SetActive(sentinel);

    WriteRawThemeBytes(path, bad_bytes);
    const ThemeLoadResult res = ThemeStorage::LoadOrCreateActive(path);
    assert(!res.ok);
    assert(res.file_existed);
    assert(!res.error_message.isEmpty());
    if (expect_line) {
        assert(res.error_line > 0);
        assert(res.error_column > 0);
    }

    assert(Theme::Active().colors.brand.primary == QStringLiteral("#112233"));
    assert(Theme::Active().metrics.button.pad_h_px == 17);
}

// Dentro do AppImage a pasta do programa é só leitura: o tema vai para a pasta do usuário.
void RunReadOnlyProgramFolderTest() {
    std::cout << "[Teste] Pasta do programa sem gravação: o tema vai para a do usuário..." << std::endl;
    QTemporaryDir temp;
    const QString file_name = QString::fromLatin1(kDefaultThemeFileName);
    const QDir root(temp.path());
    assert(root.mkpath("app") && root.mkpath("dados"));
    const QString app = root.filePath("app");
    const QString data = root.filePath("dados");
    const QString beside = QDir(app).filePath(file_name);
    const QString own = QDir(data).filePath(file_name);

    assert(ThemeStorage::FilePathToSave(app, data) == beside);
    assert(QDir(app).isEmpty());   // conferir se dá para gravar não deixa arquivo para trás

    // Pasta que não aceita gravação em nenhum sistema: ela não existe.
    const QString missing = root.filePath("nao_existe");
    assert(ThemeStorage::FilePathToSave(missing, data) == own);
    assert(ThemeStorage::FilePathToLoad(missing, data) == own);

#if defined(Q_OS_UNIX)
    assert(ThemeStorage::SaveToFile(beside, ThemePresets::SoftGraphite()));
    assert(QFile::setPermissions(app, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    if (ThemeStorage::FilePathToSave(app, data) == own) {   // root grava em qualquer pasta
        assert(ThemeStorage::FilePathToLoad(app, data) == beside);
        assert(ThemeStorage::SaveToFile(own, ThemePresets::SoftGraphite()));
        assert(ThemeStorage::FilePathToLoad(app, data) == own);
    }
    assert(QFile::setPermissions(app, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                          QFileDevice::ExeOwner));
#endif
}

void RunThemePersistenceTests() {
    QTemporaryDir temp_dir;
    assert(temp_dir.isValid());
    const QString theme_path = temp_dir.filePath(QString::fromLatin1(kDefaultThemeFileName));

    assert(ThemeStorage::DefaultFilePath().endsWith(QStringLiteral("/") + kDefaultThemeFileName));

    std::cout << "[Teste 4] Validando criação automática do arquivo .theme quando ausente..." << std::endl;
    Theme::ResetDefault();
    assert(!QFileInfo::exists(theme_path));
    const ThemeLoadResult created = ThemeStorage::LoadOrCreateActive(theme_path);
    assert(created.ok);
    assert(!created.file_existed);
    assert(QFileInfo::exists(theme_path));

    std::cout << "[Teste 5] Validando round-trip completo e edição parcial de cores/métricas..." << std::endl;
    ThemeSpec custom = ThemePresets::SoftGraphite();
    custom.colors.surface.window = QStringLiteral("#141820");
    custom.colors.surface.overlay_rgba = QStringLiteral("rgba(10, 20, 30, 0.75)");
    custom.colors.brand.primary = QStringLiteral("#FF8800");
    custom.colors.brand.secondary = QStringLiteral("#00CC99");
    custom.colors.semantic.danger = QStringLiteral("#EF4444");
    custom.metrics.typography.ui_font_family = QStringLiteral("'Inter', 'Noto Sans', sans-serif");
    custom.metrics.typography.base_font_px = 14;
    custom.metrics.typography.preset_font_pt = 9.5;
    custom.metrics.typography.body_line_height = 1.6;
    custom.metrics.shape.border_active_px = 2.0;
    custom.metrics.slider.handle_margin_v_px = -6;
    custom.metrics.panel.brush_cell_height_px = 38;
    custom.metrics.modal.about_spacing_px = 20;

    QString save_err;
    assert(ThemeStorage::SaveToFile(theme_path, custom, &save_err));
    assert(save_err.isEmpty());

    Theme::ResetDefault();
    const ThemeLoadResult reloaded = ThemeStorage::LoadOrCreateActive(theme_path);
    assert(reloaded.ok);
    assert(reloaded.file_existed);
    assert(Theme::Active().colors.surface.window == QStringLiteral("#141820"));
    assert(Theme::Active().colors.surface.overlay_rgba == QStringLiteral("rgba(10, 20, 30, 0.75)"));
    assert(Theme::Active().colors.brand.primary == QStringLiteral("#FF8800"));
    assert(Theme::Active().colors.brand.secondary == QStringLiteral("#00CC99"));
    assert(Theme::Active().colors.semantic.danger == QStringLiteral("#EF4444"));
    assert(Theme::Active().metrics.typography.base_font_px == 14);
    assert(Theme::Active().metrics.typography.preset_font_pt == 9.5);
    assert(Theme::Active().metrics.typography.body_line_height == 1.6);
    assert(Theme::Active().metrics.shape.border_active_px == 2.0);
    assert(Theme::Active().metrics.slider.handle_margin_v_px == -6);
    assert(Theme::Active().metrics.panel.brush_cell_height_px == 38);
    assert(Theme::Active().metrics.modal.about_spacing_px == 20);
    AssertAllGeneratorsClean(Theme::Active());

    Theme::ResetDefault();
    const QString partial_path = temp_dir.filePath(QStringLiteral("partial.theme"));
    WriteRawThemeBytes(partial_path, R"({"colors":{"brand":{"primary":"#ABCDEF"}},"metrics":{"button":{"pad_h_px":22}}})");
    const ThemeLoadResult partial_res = ThemeStorage::LoadOrCreateActive(partial_path);
    assert(partial_res.ok);
    assert(Theme::Active().colors.brand.primary == QStringLiteral("#ABCDEF"));
    assert(Theme::Active().colors.surface.window == QStringLiteral("#202124"));
    assert(Theme::Active().metrics.button.pad_h_px == 22);

    std::cout << "[Teste 6] Validando rejeição atômica e preservaçao do tema ativo em erros..." << std::endl;
    const QString bad_path = temp_dir.filePath(QStringLiteral("invalid.theme"));
    AssertRejectedPreservesSentinel(bad_path, "{\n  \"colors\": {\n    \"brand\": { \"primary\": \"#FF0000\", }\n  }\n}", true);
    AssertRejectedPreservesSentinel(bad_path, R"({"colors":{"brand":{"primry":"#FF0000"}}})", false);
    AssertRejectedPreservesSentinel(bad_path, R"({"metrics":{"button":{"pad_h_px":"12"}}})", false);
    AssertRejectedPreservesSentinel(bad_path, R"({"metrics":{"button":{"pad_h_px":12.5}}})", false);
    AssertRejectedPreservesSentinel(bad_path, R"({"colors":{"surface":{"window":"#ZZZZZZ"}}})", false);
    AssertRejectedPreservesSentinel(bad_path, R"json({"colors":{"surface":{"overlay_rgba":"rgba(300, 0, 0, 255)"}}})json", false);
    AssertRejectedPreservesSentinel(bad_path, R"({"colors":{"surface":{"window":"#202124; color: red"}}})", false);
    AssertRejectedPreservesSentinel(bad_path, R"({"metrics":{"typography":{"base_font_px":2}}})", false);
    AssertRejectedPreservesSentinel(bad_path, R"({"metrics":{"typography":{"ui_font_family":"'Arial'; } QWidget { color: red;"}}})", false);
    AssertRejectedPreservesSentinel(bad_path, R"({"meta":{"format":"draw-theme","version":99}})", false);
    AssertRejectedPreservesSentinel(bad_path, "", false);

    Theme::ResetDefault();
}

int CountCheckMarkPixels(bool checked) {
    constexpr int kIndicatorAreaPx = 16;
    constexpr int kMarkMinGray = 200;
    QCheckBox box;
    box.setStyleSheet(ThemeFields::BuildCheckBoxStyle(Theme::Active()));
    box.setChecked(checked);
    box.resize(kIndicatorAreaPx, kIndicatorAreaPx);
    QImage image(box.size(), QImage::Format_RGB32);
    image.fill(Qt::black);
    box.render(&image);
    int bright = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            bright += qGray(image.pixel(x, y)) > kMarkMinGray ? 1 : 0;
        }
    }
    return bright;
}

// SVG em folha de estilo precisa de um plugin do Qt que o pacote do Windows nao leva: la a marca sumia.
void RunCheckMarkTest() {
    assert(!Theme::InkStyleSheet().contains(QStringLiteral(".svg")));
    assert(CountCheckMarkPixels(false) == 0);
    assert(CountCheckMarkPixels(true) > 0);
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    std::cout << "[Teste 1] Validando preset SoftGraphite padrao e ausência de placeholders..." << std::endl;
    Theme::ResetDefault();
    const ThemeSpec& def_spec = Theme::Active();
    const QString def_qss = Theme::InkStyleSheet();
    AssertAllGeneratorsClean(def_spec);
    assert(def_qss.contains("#202124"));
    assert(def_qss.contains("#8297A5"));
    assert(ThemeProject::WorkspaceWidgetsTheme::LauncherSkewButtonStyle(false, def_spec).isEmpty());

    std::cout << "[Teste 2] Validando mutacao em runtime de cores, tamanhos e espacamentos..." << std::endl;
    ThemeSpec custom = ThemePresets::SoftGraphite();
    custom.colors.surface.window = QStringLiteral("#123456");
    custom.colors.surface.modal = QStringLiteral("#191A22");
    custom.colors.brand.primary = QStringLiteral("#FF8800");
    custom.colors.brand.secondary = QStringLiteral("#00DDAA");
    custom.colors.brand.secondary_text = QStringLiteral("#11EEBB");
    custom.colors.semantic.accent_info = QStringLiteral("#22CCFF");
    custom.colors.semantic.raster_active_bg = QStringLiteral("#2A3B4C");

    custom.metrics.button.pad_v_px = 9;
    custom.metrics.button.pad_h_px = 18;
    custom.metrics.slider.groove_height_px = 7;
    custom.metrics.scrollbar.thickness_px = 11;
    custom.metrics.shape.radius_md_px = 9;
    custom.metrics.typography.title_font_px = 24;
    custom.metrics.panel.brush_cell_height_px = 36;
    custom.metrics.modal.about_spacing_px = 18;

    Theme::SetActive(custom);
    AssertAllGeneratorsClean(Theme::Active());

    const QString custom_qss = Theme::InkStyleSheet();
    assert(custom_qss != def_qss);
    assert(custom_qss.contains("#123456"));
    assert(custom_qss.contains("#FF8800"));
    assert(custom_qss.contains("padding: 9px 18px;"));
    assert(custom_qss.contains("height: 7px;"));
    assert(custom_qss.contains("width: 11px;"));
    assert(custom_qss.contains("border-radius: 9px;"));

    const QString about_css = ThemeProject::AboutModalTheme::TitleLabelStyle();
    assert(about_css.contains("font-size: 24px;"));
    assert(about_css.contains("#22CCFF"));
    assert(ThemeProject::AboutModalTheme::SubtitleLabelStyle().contains("#11EEBB"));

    const QString layer_row_css = ThemeProject::LayerPanelTheme::RowStyle(true, true, true);
    assert(layer_row_css.contains("#00DDAA"));

    const auto cell_colors = ThemeProject::ToolPanelTheme::CellPaintColors(true, false, false);
    assert(cell_colors.background == QColor("#2A3B4C"));
    assert(cell_colors.border == QColor("#22CCFF"));
    assert(Theme::Active().metrics.panel.brush_cell_height_px == 36);
    assert(Theme::Active().metrics.modal.about_spacing_px == 18);

    std::cout << "[Teste 3] Validando Theme::Apply e ApplyToOpenApplication..." << std::endl;
    QMainWindow win;
    QDialog dlg;
    Theme::Apply(&win);
    assert(win.styleSheet() == custom_qss);

    Theme::ResetDefault();
    assert(Theme::Active().colors.surface.window == QStringLiteral("#202124"));
    Theme::ApplyToOpenApplication();
    assert(win.styleSheet() == Theme::InkStyleSheet());
    assert(dlg.styleSheet().isEmpty());

    RunReadOnlyProgramFolderTest();
    RunThemePersistenceTests();

    std::cout << "[Teste] Marca da caixa de selecao..." << std::endl;
    RunCheckMarkTest();

    std::cout << "Todos os testes do sistema modular de temas passaram!" << std::endl;
    return 0;
}
