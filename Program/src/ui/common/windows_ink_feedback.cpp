#include "windows_ink_feedback.hpp"
#include <QWidget>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "../../core/base/logger.hpp"
#include <cstdlib>
#include <string_view>
#endif

namespace Draw {

#if defined(_WIN32)

namespace {

// Diagnóstico: DRAW_INK_FEEDBACK=1 deixa o retorno do Windows Ink como o sistema traz, para
// comparar numa mesa de verdade se algum incômodo vem destes ajustes.
constexpr const char* kKeepInkFeedbackEnv = "DRAW_INK_FEEDBACK";

bool KeepSystemInkFeedback() noexcept {
    const char* value = std::getenv(kKeepInkFeedbackEnv);
    return value && *value != '\0' && std::string_view(value) != "0";
}

// Valores de FEEDBACK_TYPE (winuser.h, Windows 8+). Declarados aqui porque os cabeçalhos do MinGW
// só os expõem com _WIN32_WINNT >= 0x0602, e a função é carregada em tempo de execução: no
// Windows 7 ela não existe e o resto do arquivo segue valendo.
enum InkFeedbackType : int {
    kFeedbackTouchContactVisualization = 1,
    kFeedbackPenBarrelVisualization = 2,
    kFeedbackPenTap = 3,
    kFeedbackPenDoubleTap = 4,
    kFeedbackPenPressAndHold = 5,
    kFeedbackPenRightTap = 6,
    kFeedbackTouchTap = 7,
    kFeedbackTouchDoubleTap = 8,
    kFeedbackTouchPressAndHold = 9,
    kFeedbackTouchRightTap = 10,
    kFeedbackGesturePressAndTap = 11
};

constexpr InkFeedbackType kDisabledFeedback[] = {
    kFeedbackTouchContactVisualization, kFeedbackPenBarrelVisualization, kFeedbackPenTap,
    kFeedbackPenDoubleTap, kFeedbackPenPressAndHold, kFeedbackPenRightTap, kFeedbackTouchTap,
    kFeedbackTouchDoubleTap, kFeedbackTouchPressAndHold, kFeedbackTouchRightTap,
    kFeedbackGesturePressAndTap};

// Propriedade de janela lida pelo serviço de caneta do Windows (Tablet PC): bits TABLET_DISABLE_*.
constexpr const wchar_t* kPenServiceProperty = L"MicrosoftTabletPenServiceProperty";
constexpr DWORD kTabletDisablePressAndHold = 0x00000001;
constexpr DWORD kTabletDisablePenTapFeedback = 0x00000008;
constexpr DWORD kTabletDisablePenBarrelFeedback = 0x00000010;
constexpr DWORD kTabletDisableFlicks = 0x00010000;
constexpr DWORD kPenServiceFlags = kTabletDisablePressAndHold | kTabletDisablePenTapFeedback |
                                   kTabletDisablePenBarrelFeedback | kTabletDisableFlicks;

using SetWindowFeedbackSettingFn = BOOL(WINAPI*)(HWND, int, DWORD, UINT32, const void*);

SetWindowFeedbackSettingFn ResolveSetWindowFeedbackSetting() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) {
        return nullptr;
    }
    return reinterpret_cast<SetWindowFeedbackSettingFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "SetWindowFeedbackSetting")));
}

void DisableFeedbackSettings(HWND hwnd) {
    static const SetWindowFeedbackSettingFn set_feedback = ResolveSetWindowFeedbackSetting();
    if (!set_feedback) {
        return;
    }
    const BOOL disabled = FALSE;
    for (const InkFeedbackType feedback : kDisabledFeedback) {
        if (!set_feedback(hwnd, feedback, 0, sizeof(disabled), &disabled)) {
            LOG_DEBUG("Entrada", "SetWindowFeedbackSetting({}) recusado (erro {}).",
                      static_cast<int>(feedback), static_cast<unsigned long>(GetLastError()));
        }
    }
}

void DisablePenServiceGestures(HWND hwnd) {
    // O átomo garante que o nome da propriedade exista durante o SetProp (receita da Microsoft).
    const ATOM atom = GlobalAddAtomW(kPenServiceProperty);
    SetPropW(hwnd, kPenServiceProperty, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(kPenServiceFlags)));
    GlobalDeleteAtom(atom);
}

} // namespace

void DisableWindowsInkFeedback(QWidget* widget) {
    if (!widget || KeepSystemInkFeedback()) {
        return;
    }
    QWidget* top = widget->window();
    if (!top || !top->testAttribute(Qt::WA_WState_Created)) {
        return;   // sem janela nativa ainda; a próxima exibição chama de novo
    }
    const HWND hwnd = reinterpret_cast<HWND>(top->winId());
    if (!hwnd) {
        return;
    }
    DisableFeedbackSettings(hwnd);
    DisablePenServiceGestures(hwnd);
}

#else

void DisableWindowsInkFeedback(QWidget*) {}

#endif

} // namespace Draw
