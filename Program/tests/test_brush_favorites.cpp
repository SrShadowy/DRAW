// F34c — favoritos na barra da esquerda: o id estável sobrevive no settings.bin, criar por drop na
// área livre, clicar escolhe sub-ferramenta + pincel, botão direito abre o menu (configurações ou
// remover), arrastar reordena e o que não cabe na altura vai para o menu "mais". Pincel apagado: o
// atalho some e as preferências são podadas. F34f: o atalho de teclado do pincel na aba da barra.
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/io/user_settings_favorites_io.hpp"
#include "../src/io/user_settings_io.hpp"
#include "../src/io/user_settings_strip_io.hpp"
#include "../src/ui/brush/brush_editor_dialog.hpp"
#include "../src/ui/brush/brush_preset_drag.hpp"
#include "../src/ui/brush/brush_shortcuts.hpp"
#include "../src/ui/shortcuts/shortcut_registry.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_strip_order.hpp"
#include "../src/ui/tool_panels/tool_strip_widget.hpp"
#include "../src/ui/workspace/user_settings_store.hpp"

#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QKeySequenceEdit>
#include <QMenu>
#include <QMimeData>
#include <QMessageBox>
#include <QShortcut>
#include <QTimer>
#include <QTemporaryDir>
#include <QToolButton>
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;

namespace {

// O `accept()` é protegido no diálogo; o teste o expõe para salvar sem abrir a janela.
struct TestableEditor : BrushEditorDialog {
    using BrushEditorDialog::BrushEditorDialog;
    using BrushEditorDialog::accept;
};

constexpr int kStripWidth = 120;
constexpr int kTallStrip = 900;
constexpr int kShortStrip = 520;   // cabe nas ferramentas fixas e só 2 favoritos + "mais"
constexpr int kFreeAreaInsetPx = 4;
constexpr int kOffscreenWidth = 600;
constexpr int kOffscreenHeight = 900;

bool PresetExists(const std::string& key) {
    for (const BrushPreset& preset : BrushManager::Instance().Presets()) {
        if (BrushPresetKey(preset).toStdString() == key) {
            return true;
        }
    }
    return false;
}

void SendPresetDrop(QWidget* target, const QPoint& at, const QString& preset_id) {
    QMimeData mime;
    mime.setData(QString::fromLatin1(kBrushPresetIdMime), preset_id.toUtf8());
    QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enter);
    assert(enter.isAccepted());
    QDropEvent drop(QPointF(at), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &drop);
    assert(drop.isAccepted());
}

// F34e: arraste de um item da própria barra (fixo ou atalho), sem abrir o loop modal do QDrag.
void SendEntryDrop(QWidget* target, const QPoint& at, const ToolStripEntry& entry) {
    const std::unique_ptr<QMimeData> mime(MakeToolStripEntryMime(entry));
    QDragEnterEvent enter(at, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enter);
    assert(enter.isAccepted());
    QDropEvent drop(QPointF(at), Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &drop);
    assert(drop.isAccepted());
}

QToolButton* FindVisibleButton(ToolStripWidget& strip, const QString& tooltip_part) {
    for (QToolButton* button : strip.findChildren<QToolButton*>()) {
        if (button->isVisible() && button->toolTip().contains(tooltip_part)) {
            return button;
        }
    }
    return nullptr;
}

size_t CategoryIndex(const std::vector<ToolStripEntry>& entries, ToolCategory cat) {
    for (size_t i = 0; i < entries.size(); ++i) {
        if (!entries[i].is_favorite && entries[i].category == cat) {
            return i;
        }
    }
    return entries.size();
}

// [1] settings.bin: a lista volta igual, arquivo antigo continua valendo e o saneamento corta.
void TestFavoritesSettingsRoundTrip() {
    std::cout << "[1] settings.bin: lista de favoritos ida e volta; arquivo antigo = vazio\n";
    QTemporaryDir dir;
    assert(dir.isValid());
    const std::string path = (std::filesystem::path(dir.path().toStdString()) / "settings.bin").string();

    FavoritePresetsData favorites;
    favorites.preset_ids = {"builtin_pen", "builtin_oil", "builtin_airbrush"};
    UserSettings settings;
    settings.favorites = favorites;
    assert(UserSettingsIO::Save(path, settings));

    UserSettings loaded;
    assert(UserSettingsIO::Load(path, loaded));
    assert(loaded.favorites == favorites);

    // Arquivo sem o apêndice (o de antes da F34c): nenhum favorito, o resto intacto.
    UserSettings plain;
    plain.history_max_steps = 321;
    assert(UserSettingsIO::Save(path, plain));
    UserSettings plain_loaded;
    assert(UserSettingsIO::Load(path, plain_loaded));
    assert(plain_loaded.favorites.preset_ids.empty());
    assert(plain_loaded.history_max_steps == 321);

    FavoritePresetsData messy;
    messy.preset_ids = {"a", "", "a", std::string(kMaxFavoriteIdBytes + 1, 'x')};
    UserSettingsFavoritesIO::Sanitize(messy);
    assert(messy.preset_ids.size() == 1);
    assert(messy.preset_ids[0] == "a");

    FavoritePresetsData many;
    for (uint32_t i = 0; i < kMaxFavoritePresets + 5; ++i) {
        many.preset_ids.push_back("user_fav_" + std::to_string(i));
    }
    UserSettingsFavoritesIO::Sanitize(many);
    assert(many.preset_ids.size() == kMaxFavoritePresets);
}

// [2] A ponte da UI (UserSettingsStore) grava e relê os favoritos.
void TestStorePersistsFavorites() {
    std::cout << "[2] UserSettingsStore: favoritos gravados e relidos\n";
    QTemporaryDir dir;
    assert(dir.isValid());
    {
        UserSettingsStore store;
        assert(!store.Initialize(dir.path()));
        FavoritePresetsData favorites;
        favorites.preset_ids = {"builtin_pen", "builtin_oil"};
        store.SetFavoritePresets(favorites);
        store.SaveNow();
    }
    UserSettingsStore reloaded;
    reloaded.Initialize(dir.path());
    assert(reloaded.Settings().favorites.preset_ids.size() == 2);
    assert(reloaded.Settings().favorites.preset_ids[0] == "builtin_pen");
    assert(reloaded.Settings().favorites.preset_ids[1] == "builtin_oil");
}

// [3] Drop na área livre cria o atalho e o clique escolhe sub-ferramenta + pincel de uma vez.
void TestDropAndClickSelectsPreset() {
    std::cout << "[3] drop na área livre + clique escolhe sub-ferramenta e pincel\n";
    assert(PresetExists("builtin_pen"));
    ToolPanelWidget panel;
    panel.resize(kOffscreenWidth, kOffscreenHeight);
    panel.show();
    QApplication::processEvents();
    ToolStripWidget* strip = panel.GetToolStrip();
    assert(strip);
    strip->SetFavorites({});
    assert(strip->Favorites().empty());

    const QPoint free_area(strip->width() / 2, strip->height() - kFreeAreaInsetPx);
    SendPresetDrop(strip, free_area, QStringLiteral("builtin_pen"));
    QApplication::processEvents();

    assert(strip->Favorites().size() == 1);
    assert(strip->Favorites()[0] == QStringLiteral("builtin_pen"));
    QToolButton* shortcut = strip->FavoriteButton(QStringLiteral("builtin_pen"));
    assert(shortcut && shortcut->isVisible());

    shortcut->click();
    QApplication::processEvents();
    assert(panel.ActivePresetId() == "builtin_pen");
    assert(panel.ActiveCategory() == ToolCategory::Pen);
    panel.hide();
}

// [4] Arrastar um atalho sobre outro reordena (mesma lista, id estável).
void TestReorderFavorites() {
    std::cout << "[4] arrastar um atalho sobre outro reordena\n";
    ToolStripWidget strip;
    strip.resize(kStripWidth, kTallStrip);
    strip.show();
    QApplication::processEvents();
    strip.SetFavorites({QStringLiteral("builtin_pen"), QStringLiteral("builtin_oil"),
                        QStringLiteral("builtin_airbrush")});
    assert(strip.Favorites().size() == 3);

    QToolButton* target = strip.FavoriteButton(QStringLiteral("builtin_airbrush"));
    assert(target && target->isVisible());
    const QPoint at = target->mapTo(&strip, QPoint(target->width() / 2, target->height() * 3 / 4));
    SendPresetDrop(&strip, at, QStringLiteral("builtin_pen"));
    QApplication::processEvents();

    assert(strip.Favorites().size() == 3);
    assert(strip.Favorites()[0] == QStringLiteral("builtin_oil"));
    assert(strip.Favorites()[1] == QStringLiteral("builtin_airbrush"));
    assert(strip.Favorites()[2] == QStringLiteral("builtin_pen"));
    strip.hide();
}

// [5] F34f: o botão direito abre o menu do atalho (configurações ou remover) em vez de remover.
void TestFavoriteContextMenu() {
    std::cout << "[5] botão direito abre o menu: configurações ou remover\n";
    ToolStripWidget strip;
    strip.resize(kStripWidth, kTallStrip);
    strip.show();
    QApplication::processEvents();
    strip.SetFavorites({QStringLiteral("builtin_pen"), QStringLiteral("builtin_oil")});

    QToolButton* shortcut = strip.FavoriteButton(QStringLiteral("builtin_pen"));
    assert(shortcut && shortcut->isVisible());
    QContextMenuEvent context(QContextMenuEvent::Mouse, QPoint(2, 2),
                              shortcut->mapToGlobal(QPoint(2, 2)));
    QApplication::sendEvent(shortcut, &context);

    auto* menu = strip.findChild<QMenu*>();
    assert(menu && menu->isVisible());
    QAction* settings = nullptr;
    QAction* remove = nullptr;
    for (QAction* action : menu->actions()) {
        if (action->text().contains(QStringLiteral("Configurações"))) {
            settings = action;
        } else if (action->text().contains(QStringLiteral("Remover"))) {
            remove = action;
        }
    }
    assert(settings && remove);
    // Abrir o menu não remove nada; "Configurações" só pede o editor.
    assert(strip.Favorites().size() == 2);
    QString edit_requested;
    QObject::connect(&strip, &ToolStripWidget::editFavoriteRequested,
                     [&edit_requested](const QString& id) { edit_requested = id; });
    settings->trigger();
    assert(edit_requested == QStringLiteral("builtin_pen"));
    assert(strip.Favorites().size() == 2);
    remove->trigger();
    assert(strip.Favorites().size() == 1);
    assert(strip.Favorites()[0] == QStringLiteral("builtin_oil"));
    menu->close();   // WA_DeleteOnClose

    assert(strip.RemoveFavorite(QStringLiteral("builtin_oil")));
    assert(strip.Favorites().empty());
    assert(!strip.RemoveFavorite(QStringLiteral("builtin_oil")));
    strip.hide();
}

// [6] Pincel apagado: RefreshFavorites poda e avisa (as preferências acompanham).
void TestDeletedPresetPrunesShortcut() {
    std::cout << "[6] pincel apagado some do atalho e avisa as preferências\n";
    auto& manager = BrushManager::Instance();
    BrushPreset temp;
    temp.id = "user_favorite_temp";
    temp.name = "Favorito Temporário";
    temp.is_builtin = false;
    temp.tool_category = ToolCategory::Brush;
    const size_t index = manager.AddPreset(temp);
    assert(PresetExists("user_favorite_temp"));

    ToolStripWidget strip;
    strip.resize(kStripWidth, kTallStrip);
    strip.show();
    QApplication::processEvents();
    strip.SetFavorites({QStringLiteral("builtin_pen"), QStringLiteral("user_favorite_temp")});

    int changes = 0;
    QObject::connect(&strip, &ToolStripWidget::favoritesChanged,
                     [&changes](const std::vector<QString>&) { ++changes; });
    assert(manager.RemovePreset(index));
    strip.RefreshFavorites();

    assert(changes == 1);
    assert(strip.Favorites().size() == 1);
    assert(strip.Favorites()[0] == QStringLiteral("builtin_pen"));
    assert(strip.FavoriteButton(QStringLiteral("user_favorite_temp")) == nullptr);
    strip.hide();
}

// [7] Altura curta: o que não cabe fica no menu "mais"; painel alto mostra todos.
void TestOverflowGoesToMoreMenu() {
    std::cout << "[7] altura limitada: sobra vai para o menu mais\n";
    const std::vector<QString> ids = {
        QStringLiteral("builtin_pen"), QStringLiteral("builtin_oil"),
        QStringLiteral("builtin_airbrush"), QStringLiteral("builtin_water"),
        QStringLiteral("builtin_flat")};
    ToolStripWidget strip;
    strip.resize(kStripWidth, kTallStrip);
    strip.show();
    QApplication::processEvents();
    strip.SetFavorites(ids);
    for (const QString& id : ids) {
        assert(strip.IsFavoriteShown(id));
    }
    assert(strip.MoreButton() && !strip.MoreButton()->isVisible());

    strip.resize(kStripWidth, kShortStrip);
    QApplication::processEvents();
    assert(!strip.IsFavoriteShown(ids.back()));
    assert(strip.MoreButton() && strip.MoreButton()->isVisible());
    strip.hide();
}

// [8] F34e: a ordem única (fixas + atalhos) ida e volta no settings.bin e o saneamento corta.
void TestStripOrderSettingsRoundTrip() {
    std::cout << "[8] settings.bin: ordem única da barra ida e volta; sem anexo = vazio\n";
    QTemporaryDir dir;
    assert(dir.isValid());
    const std::string path = (std::filesystem::path(dir.path().toStdString()) / "settings.bin").string();

    ToolStripOrderData order;
    order.entries = {
        {false, "brush"},
        {true, "builtin_oil"},
        {false, "navigation"},
        {true, "builtin_pen"},
    };
    UserSettings settings;
    settings.strip_order = order;
    settings.favorites.preset_ids = {"builtin_oil", "builtin_pen"};
    assert(UserSettingsIO::Save(path, settings));

    UserSettings loaded;
    assert(UserSettingsIO::Load(path, loaded));
    assert(loaded.strip_order == order);
    assert(loaded.favorites.preset_ids == settings.favorites.preset_ids);

    // Arquivo de antes da F34e (sem o apêndice): ordem vazia, favoritos intactos.
    UserSettings plain;
    plain.favorites.preset_ids = {"builtin_pen"};
    assert(UserSettingsIO::Save(path, plain));
    UserSettings plain_loaded;
    assert(UserSettingsIO::Load(path, plain_loaded));
    assert(plain_loaded.strip_order.entries.empty());
    assert(plain_loaded.favorites.preset_ids == plain.favorites.preset_ids);

    ToolStripOrderData messy;
    messy.entries = {
        {false, ""},
        {true, "a"},
        {true, "a"},
        {false, std::string(kMaxStripEntryKeyBytes + 1, 'x')},
    };
    UserSettingsStripIO::Sanitize(messy);
    assert(messy.entries.size() == 1);
    assert(messy.entries[0].is_favorite && messy.entries[0].key == "a");

    ToolStripOrderData many;
    for (uint32_t i = 0; i < kMaxStripEntries + 5; ++i) {
        many.entries.push_back({true, "user_strip_" + std::to_string(i)});
    }
    UserSettingsStripIO::Sanitize(many);
    assert(many.entries.size() == kMaxStripEntries);
}

// [9] A ponte da UI grava e relê a ordem, inclusive com um atalho entre as fixas.
void TestStorePersistsStripOrder() {
    std::cout << "[9] UserSettingsStore: ordem única gravada e relida\n";
    QTemporaryDir dir;
    assert(dir.isValid());
    ToolStripOrderData order;
    order.entries = {
        {false, "pen"},
        {true, "builtin_oil"},
        {false, "brush"},
    };
    {
        UserSettingsStore store;
        assert(!store.Initialize(dir.path()));
        store.SetStripOrder(order);
        store.SaveNow();
    }
    UserSettingsStore reloaded;
    reloaded.Initialize(dir.path());
    assert(reloaded.Settings().strip_order == order);
}

// [10] Uma lista só: o atalho fica entre as fixas, arrastar fixa/favorita para cima/baixo
// reordena, e a quantidade de ferramentas fixas nunca muda.
void TestStripOrderInterleavesAndReorders() {
    std::cout << "[10] ordem única: atalho entre as fixas + arrastar fixa e atalho\n";
    ToolStripWidget strip;
    strip.resize(kStripWidth, kTallStrip);
    strip.show();
    QApplication::processEvents();

    const QString oil = QStringLiteral("builtin_oil");
    strip.SetFavorites({oil});
    assert(strip.Order().size() == DefaultToolStripEntries().size() + 1);

    // Intercala o atalho do óleo entre Caneta e Lápis.
    std::vector<ToolStripEntry> wanted;
    for (const ToolStripEntry& entry : strip.Order()) {
        if (entry.is_favorite) {
            continue;
        }
        if (entry.category == ToolCategory::Pencil) {
            ToolStripEntry favorite;
            favorite.is_favorite = true;
            favorite.preset_id = oil;
            wanted.push_back(favorite);
        }
        wanted.push_back(entry);
    }
    strip.SetOrder(wanted);
    QApplication::processEvents();
    std::vector<ToolStripEntry> applied = strip.Order();
    assert(applied.size() == DefaultToolStripEntries().size() + 1);
    const size_t favorite_at = CategoryIndex(applied, ToolCategory::Pencil) - 1;
    assert(applied[favorite_at].is_favorite && applied[favorite_at].preset_id == oil);
    assert(CategoryIndex(applied, ToolCategory::Pen) + 1 == favorite_at);

    // Arrastar a fixa Pincel para cima da Caneta, pela alça da própria barra (MIME próprio).
    int order_changes = 0;
    QObject::connect(&strip, &ToolStripWidget::orderChanged,
                     [&order_changes](const std::vector<ToolStripEntry>&) { ++order_changes; });
    QToolButton* pen = FindVisibleButton(strip, QStringLiteral("Caneta / Tinta"));
    assert(pen);
    ToolStripEntry brush_entry;
    brush_entry.category = ToolCategory::Brush;
    SendEntryDrop(&strip, pen->mapTo(&strip, QPoint(pen->width() / 2, 1)), brush_entry);
    QApplication::processEvents();
    assert(order_changes == 1);
    applied = strip.Order();
    assert(CategoryIndex(applied, ToolCategory::Brush) + 1 ==
           CategoryIndex(applied, ToolCategory::Pen));

    // Arrastar o atalho do óleo para o topo da lista.
    ToolStripEntry favorite_entry;
    favorite_entry.is_favorite = true;
    favorite_entry.preset_id = oil;
    QToolButton* navigation = FindVisibleButton(strip, QStringLiteral("Navegação"));
    assert(navigation);
    SendEntryDrop(&strip, navigation->mapTo(&strip, QPoint(navigation->width() / 2, 1)),
                  favorite_entry);
    QApplication::processEvents();
    applied = strip.Order();
    assert(applied.front().is_favorite && applied.front().preset_id == oil);
    strip.hide();
}

// [11] Upgrade da F34c: só havia a lista de favoritos; ela entra depois das fixas.
void TestFavoritesUpgradeUsesFactoryOrder() {
    std::cout << "[11] upgrade da F34c: favoritos entram depois das fixas\n";
    const std::vector<QString> favorites = {QStringLiteral("builtin_oil"),
                                             QStringLiteral("builtin_pen")};
    const std::vector<ToolStripEntry> entries = EntriesWithFavorites(favorites);
    const std::vector<ToolStripEntry> fixed = DefaultToolStripEntries();
    assert(entries.size() == fixed.size() + favorites.size());
    for (size_t i = 0; i < fixed.size(); ++i) {
        assert(entries[i] == fixed[i]);
    }
    for (size_t i = 0; i < favorites.size(); ++i) {
        assert(entries[fixed.size() + i].is_favorite);
        assert(entries[fixed.size() + i].preset_id == favorites[i]);
    }

    ToolStripWidget strip;
    strip.resize(kStripWidth, kTallStrip);
    strip.show();
    QApplication::processEvents();
    strip.SetFavorites(favorites);
    assert(strip.Order() == entries);
    assert(strip.Favorites() == favorites);
    strip.hide();
}

// [12] Saneamento da lista: repetidas saem, categoria desconhecida cai, fixas ausentes voltam.
void TestStripOrderNormalize() {
    std::cout << "[12] saneamento: repetidas, categoria desconhecida e fixas ausentes\n";
    ToolStripEntry favorite;
    favorite.is_favorite = true;
    favorite.preset_id = QStringLiteral("builtin_pen");
    std::vector<ToolStripEntry> messy = {
        favorite,
        favorite,
        {false, ToolCategory::Pen, {}},
        {false, ToolCategory::Pen, {}},
        {false, ToolCategory::All, {}},
    };
    const std::vector<ToolStripEntry> normalized = NormalizeToolStripEntries(messy);
    assert(normalized.size() == DefaultToolStripEntries().size() + 1);
    assert(normalized.front().is_favorite && normalized.front().preset_id == QStringLiteral("builtin_pen"));
    assert(!normalized[1].is_favorite && normalized[1].category == ToolCategory::Pen);
    assert(NormalizeToolStripEntries(normalized) == normalized);   // idempotente

    ToolStripEntry guide;
    guide.category = ToolCategory::Guide;
    const std::unique_ptr<QMimeData> mime(MakeToolStripEntryMime(guide));
    const auto parsed = ToolStripEntryFromMime(mime.get());
    assert(parsed.has_value() && !parsed->is_favorite && parsed->category == ToolCategory::Guide);
    QMimeData invalid;
    invalid.setData(QString::fromLatin1(kToolStripEntryMime), QByteArray("9|nao-existe"));
    assert(!ToolStripEntryFromMime(&invalid).has_value());
}

// [13] F34f: atalho do pincel — JSON, aba da barra no editor e disparo na faixa.
void TestToolbarShortcut() {
    std::cout << "[13] atalho do pincel: JSON, aba da barra e disparo\n";
    BrushPreset preset;
    preset.id = "user_shortcut_brush";
    preset.name = "Pincel com Atalho";
    preset.toolbar_shortcut = "Ctrl+Alt+9";

    const std::string json = BrushPresetsJson({preset});
    std::vector<BrushPreset> parsed;
    assert(ParseBrushPresetsJson(json, parsed));
    assert(parsed.size() == 1 && parsed[0].toolbar_shortcut == "Ctrl+Alt+9");

    // Arquivo não confiável: atalho acima do teto é ignorado (fica sem atalho).
    const std::string long_json =
        "[{\"id\": \"x\", \"name\": \"x\", \"category\": \"Custom\", \"params\": {}, "
        "\"toolbar_shortcut\": \"" + std::string(kBrushShortcutMaxChars + 1, 'k') + "\"}]";
    parsed.clear();
    assert(ParseBrushPresetsJson(long_json, parsed));
    assert(parsed.size() == 1 && parsed[0].toolbar_shortcut.empty());

    // A aba "Barra de ferramentas" tem o ícone e o atalho; salvar guarda a combinação.
    TestableEditor dlg(preset);
    assert(dlg.findChild<QWidget*>(QStringLiteral("tabToolbar")));
    auto* edit = dlg.findChild<QKeySequenceEdit*>(QStringLiteral("editShortcut"));
    auto* icon = dlg.findChild<QComboBox*>(QStringLiteral("comboIcon"));
    assert(edit && icon);
    assert(edit->keySequence() == QKeySequence(QStringLiteral("Ctrl+Alt+9")));
    edit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+8")));
    dlg.accept();
    assert(dlg.GetPreset().toolbar_shortcut == "Ctrl+Alt+8");

    // Na faixa, o atalho configurado escolhe o pincel (mesmo sinal do clique).
    auto& manager = BrushManager::Instance();
    int oil_idx = -1;
    for (std::size_t i = 0; i < manager.Presets().size(); ++i) {
        if (manager.Presets()[i].id == "builtin_oil") {
            oil_idx = static_cast<int>(i);
        }
    }
    assert(oil_idx >= 0);
    BrushPreset oil = *manager.GetPreset(static_cast<std::size_t>(oil_idx));
    const std::string before = oil.toolbar_shortcut;
    oil.toolbar_shortcut = "Ctrl+Alt+7";
    assert(manager.UpdatePreset(static_cast<std::size_t>(oil_idx), oil));

    ToolStripWidget strip;
    strip.resize(kStripWidth, kTallStrip);
    strip.show();
    QApplication::processEvents();
    strip.SetFavorites({QStringLiteral("builtin_oil")});
    QShortcut* shortcut = nullptr;
    for (QShortcut* candidate : strip.findChildren<QShortcut*>()) {
        if (candidate->key() == QKeySequence(QStringLiteral("Ctrl+Alt+7"))) {
            shortcut = candidate;
        }
    }
    assert(shortcut);
    QString selected;
    QObject::connect(&strip, &ToolStripWidget::favoriteSelected,
                     [&selected](const QString& id) { selected = id; });
    emit shortcut->activated();
    assert(selected == QStringLiteral("builtin_oil"));
    strip.hide();

    // Devolve o preset ao estado de antes (a suíte compartilha o BrushManager).
    oil.toolbar_shortcut = before;
    assert(manager.UpdatePreset(static_cast<std::size_t>(oil_idx), oil));
}

// [15] F34: "Pincel favorito N" segue a posição na barra, não o pincel.
void TestFavoriteByPosition() {
    std::cout << "[15] atalho por posição: a tecla mostra na dica e acompanha a ordem\n";
    assert(FavoriteOfShortcutAction(ShortcutAction::Favorite1) == size_t{0});
    assert(FavoriteOfShortcutAction(ShortcutAction::Favorite10) == size_t{9});
    assert(!FavoriteOfShortcutAction(ShortcutAction::BrushDensity100) && !FavoriteOfShortcutAction(ShortcutAction::FileNew));
    assert(ShortcutActionOfFavorite(1) == ShortcutAction::Favorite2 && !ShortcutActionOfFavorite(10));

    const auto& presets = BrushManager::Instance().Presets();
    assert(presets.size() >= 2);
    const QString first = QString::fromStdString(presets[0].id);
    const QString second = QString::fromStdString(presets[1].id);
    ShortcutRegistry registry;
    assert(registry.ActiveSequences(ShortcutAction::Favorite2).isEmpty());   // sem tecla de fábrica
    assert(registry.Assign(ShortcutAction::Favorite2, 0, QKeySequence(QStringLiteral("Ctrl+Alt+2"))).Ok());
    ToolStripWidget strip;
    strip.SetFavorites({first, second});
    strip.SetShortcutRegistry(registry);
    const auto shows_key = [&strip](const QString& id) {
        return strip.FavoriteButton(id)->toolTip().contains(QKeySequence(QStringLiteral("Ctrl+Alt+2")).toString(QKeySequence::NativeText));
    };
    assert(!shows_key(first) && shows_key(second));
    strip.SetFavorites({second, first});
    assert(shows_key(first) && !shows_key(second));
}

// Fecha a caixa de aviso que o editor abre ao recusar e guarda o texto dela.
void DismissWarning(QString& text) {
    QTimer::singleShot(0, [&text]() {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            text = box->text();
            box->accept();
        }
    });
}

// [14] F34f: conflito com as teclas vigentes do programa (não as de fábrica) e entre pincéis.
void TestShortcutConflicts() {
    std::cout << "[14] atalho do pincel: conflito com tecla remapeada, cópia e importação\n";
    const QKeySequence freed(QStringLiteral("B"));       // era do Pincel
    const QKeySequence taken(QStringLiteral("Ctrl+Alt+6"));   // livre de fábrica, agora do Pincel
    ShortcutRegistry registry;
    const auto brush_action = registry.Find(freed);
    assert(brush_action);
    assert(registry.Assign(*brush_action, 0, taken).Ok());

    BrushPreset preset;
    preset.id = "user_conflict_brush";
    preset.name = "Pincel em Conflito";
    TestableEditor dlg(preset);
    dlg.SetShortcutRegistry(&registry);
    auto* edit = dlg.findChild<QKeySequenceEdit*>(QStringLiteral("editShortcut"));
    assert(edit);
    edit->setKeySequence(taken);
    QString warning;
    DismissWarning(warning);
    dlg.accept();
    assert(dlg.GetPreset().toolbar_shortcut.empty());
    assert(warning.contains(QStringLiteral("Ctrl+Alt+6")));
    edit->setKeySequence(freed);   // a tecla que o usuário liberou agora serve para o pincel
    dlg.accept();
    assert(dlg.GetPreset().toolbar_shortcut == "B");

    // Duplicar não copia o atalho: duas ligações na mesma tecla não disparam.
    auto& manager = BrushManager::Instance();
    preset.toolbar_shortcut = "Ctrl+Alt+6";
    const std::size_t index = manager.AddPreset(preset);
    const std::size_t copy = manager.DuplicatePreset(index);
    assert(manager.GetPreset(copy)->toolbar_shortcut.empty());
    assert(manager.GetPreset(index)->toolbar_shortcut == "Ctrl+Alt+6");
    assert(manager.RemovePreset(copy));

    // A faixa entrega a tecla ao programa enquanto ele a usa, e a devolve ao pincel depois.
    ToolStripWidget strip;
    strip.SetShortcutRegistry(registry);
    const QString id = QString::fromStdString(preset.id);
    strip.SetFavorites({id});
    assert(strip.findChildren<QShortcut*>().isEmpty());
    assert(strip.FavoriteButton(id)->toolTip().contains(QStringLiteral("sem efeito")));
    registry.ResetToDefaults();
    strip.SetShortcutRegistry(registry);
    assert(strip.findChildren<QShortcut*>().size() == 1);
    assert(!strip.FavoriteButton(id)->toolTip().contains(QStringLiteral("sem efeito")));

    // Importar: perde o atalho quem repete o programa, a biblioteca ou outro da mesma leva.
    std::vector<BrushPreset> incoming(4, preset);
    incoming[0].toolbar_shortcut = "B";
    incoming[1].toolbar_shortcut = "Ctrl+Alt+6";
    incoming[2].toolbar_shortcut = "Ctrl+Alt+5";
    incoming[3].toolbar_shortcut = "Ctrl+Alt+5";
    assert(DropTakenBrushShortcuts(incoming, registry) == 3);
    assert(incoming[2].toolbar_shortcut == "Ctrl+Alt+5");
    assert(incoming[3].toolbar_shortcut.empty());
    assert(manager.RemovePreset(index));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("LOCALAPPDATA", temp_home.path().toUtf8());
    BrushManager::SetConfigDirectory(temp_home.path().toStdString());

    QApplication app(argc, argv);

    TestFavoritesSettingsRoundTrip();
    TestStorePersistsFavorites();
    TestDropAndClickSelectsPreset();
    TestReorderFavorites();
    TestFavoriteContextMenu();
    TestDeletedPresetPrunesShortcut();
    TestOverflowGoesToMoreMenu();
    TestStripOrderSettingsRoundTrip();
    TestStorePersistsStripOrder();
    TestStripOrderInterleavesAndReorders();
    TestFavoritesUpgradeUsesFactoryOrder();
    TestStripOrderNormalize();
    TestToolbarShortcut();
    TestShortcutConflicts();
    TestFavoriteByPosition();

    std::cout << "Favoritos, ordem e atalho da barra (F34c/F34e/F34f): todos os testes passaram." << std::endl;
    return 0;
}
