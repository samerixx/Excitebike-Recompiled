#define SDL_MAIN_HANDLED
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <SDL.h>

#include "Core/Emulator.hpp"
#include "Utils/Constants.hpp"
#include "nes_track_file.h"

#include <SDL_syswm.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#endif

namespace {

struct Settings {
    bool widescreen = false;
    float master_volume = 1.0f;
    float music_volume = 1.0f;
    float effects_volume = 1.0f;
    int selected_row = 0;
    std::string status;
};

std::filesystem::path path_from_utf8(const char* text)
{
    const auto* utf8 = reinterpret_cast<const char8_t*>(text);
    return std::filesystem::path(std::u8string(utf8));
}

std::filesystem::path user_data_directory()
{
    char* preference_path = SDL_GetPrefPath("Excitebike", "ExcitebikePC");
    if (preference_path == nullptr) {
        throw std::runtime_error(
            std::string("cannot locate user data folder: ") + SDL_GetError());
    }

    std::filesystem::path directory;
    try {
        directory = path_from_utf8(preference_path);
    } catch (...) {
        SDL_free(preference_path);
        throw;
    }
    SDL_free(preference_path);
    std::filesystem::create_directories(directory);
    return directory;
}

std::filesystem::path tracks_directory()
{
    const auto directory = user_data_directory() / "tracks";
    std::filesystem::create_directories(directory);
    return directory;
}

std::filesystem::path default_rom_path()
{
    char* base_path = SDL_GetBasePath();
    if (base_path == nullptr) {
        throw std::runtime_error(
            std::string("SDL could not locate the application folder: ") + SDL_GetError());
    }
    const auto path = path_from_utf8(base_path) / "_excitebike.nes";
    SDL_free(base_path);
    return path;
}

void load_settings(Settings& settings)
{
    const auto path = user_data_directory() / "settings.ini";
    std::ifstream input(path);
    if (!input) {
        return;
    }

    int widescreen = 0;
    float master = 1.0f;
    float music = 1.0f;
    float effects = 1.0f;
    if (!(input >> widescreen >> master >> music >> effects) ||
        (widescreen != 0 && widescreen != 1) ||
        !std::isfinite(master) || !std::isfinite(music) || !std::isfinite(effects)) {
        settings.status = "SETTINGS FILE INVALID - USING DEFAULTS";
        std::cerr << "Ignoring invalid settings file: " << path.string() << '\n';
        return;
    }

    settings.widescreen = widescreen != 0;
    settings.master_volume = std::clamp(master, 0.0f, 1.0f);
    settings.music_volume = std::clamp(music, 0.0f, 1.0f);
    settings.effects_volume = std::clamp(effects, 0.0f, 1.0f);
}

void save_settings(const Settings& settings)
{
    const auto path = user_data_directory() / "settings.ini";
    std::ofstream output(path, std::ios::trunc);
    if (!output) {
        throw std::runtime_error("cannot write settings file: " + path.string());
    }
    output << (settings.widescreen ? 1 : 0) << '\n'
           << settings.master_volume << '\n'
           << settings.music_volume << '\n'
           << settings.effects_volume << '\n';
    output.close();
    if (!output) {
        throw std::runtime_error("failed to write settings file: " + path.string());
    }
}

#ifndef _WIN32
using Glyph = std::array<std::uint8_t, 5>;

Glyph glyph_for(char character)
{
    switch (character) {
    case 'A': return {2, 5, 7, 5, 5};
    case 'B': return {6, 5, 6, 5, 6};
    case 'C': return {3, 4, 4, 4, 3};
    case 'D': return {6, 5, 5, 5, 6};
    case 'E': return {7, 4, 6, 4, 7};
    case 'F': return {7, 4, 6, 4, 4};
    case 'G': return {3, 4, 5, 5, 3};
    case 'H': return {5, 5, 7, 5, 5};
    case 'I': return {7, 2, 2, 2, 7};
    case 'J': return {1, 1, 1, 5, 2};
    case 'K': return {5, 5, 6, 5, 5};
    case 'L': return {4, 4, 4, 4, 7};
    case 'M': return {5, 7, 7, 5, 5};
    case 'N': return {5, 7, 7, 7, 5};
    case 'O': return {2, 5, 5, 5, 2};
    case 'P': return {6, 5, 6, 4, 4};
    case 'Q': return {2, 5, 5, 3, 1};
    case 'R': return {6, 5, 6, 5, 5};
    case 'S': return {3, 4, 2, 1, 6};
    case 'T': return {7, 2, 2, 2, 2};
    case 'U': return {5, 5, 5, 5, 7};
    case 'V': return {5, 5, 5, 5, 2};
    case 'W': return {5, 5, 7, 7, 5};
    case 'X': return {5, 5, 2, 5, 5};
    case 'Y': return {5, 5, 2, 2, 2};
    case 'Z': return {7, 1, 2, 4, 7};
    case '0': return {7, 5, 5, 5, 7};
    case '1': return {2, 6, 2, 2, 7};
    case '2': return {6, 1, 7, 4, 7};
    case '3': return {6, 1, 3, 1, 6};
    case '4': return {5, 5, 7, 1, 1};
    case '5': return {7, 4, 6, 1, 6};
    case '6': return {3, 4, 7, 5, 7};
    case '7': return {7, 1, 2, 2, 2};
    case '8': return {7, 5, 7, 5, 7};
    case '9': return {7, 5, 7, 1, 6};
    case ':': return {0, 2, 0, 2, 0};
    case '/': return {1, 1, 2, 4, 4};
    case '-': return {0, 0, 7, 0, 0};
    case '.': return {0, 0, 0, 0, 2};
    default: return {0, 0, 0, 0, 0};
    }
}

SDL_Rect scaled_rect(const SDL_Rect& target, int x, int y, int width, int height)
{
    return {
        target.x + x * target.w / NES::NES_WIDTH,
        target.y + y * target.h / NES::NES_HEIGHT,
        std::max(1, width * target.w / NES::NES_WIDTH),
        std::max(1, height * target.h / NES::NES_HEIGHT)
    };
}

void draw_text(
    SDL_Renderer* renderer,
    const SDL_Rect& target,
    int x,
    int y,
    const std::string& text,
    SDL_Color color,
    int scale = 1)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (const char character : text) {
        const auto glyph = glyph_for(character);
        for (int row = 0; row < 5; ++row) {
            for (int column = 0; column < 3; ++column) {
                if ((glyph[static_cast<std::size_t>(row)] &
                        (1U << (2 - column))) != 0) {
                    const auto pixel = scaled_rect(
                        target, x + column * scale, y + row * scale, scale, scale);
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
        x += 4 * scale;
    }
}

void draw_settings(SDL_Renderer* renderer, const SDL_Rect& target, const Settings& settings)
{
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 4, 8, 24, 235);
    auto panel = scaled_rect(target, 18, 30, 220, 180);
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 250, 244, 224, 255);
    SDL_RenderDrawRect(renderer, &panel);

    draw_text(renderer, target, 46, 40, "EXCITEBIKE SETTINGS", {255, 247, 185, 255}, 2);
    draw_text(renderer, target, 32, 63, "ASPECT", {245, 245, 226, 255}, 2);
    draw_text(
        renderer,
        target,
        132,
        63,
        settings.widescreen ? "16:9" : "4:3",
        {255, 247, 185, 255},
        2);

    constexpr int row_y[] = {63, 91, 119, 147};
    const std::string labels[] = {"ASPECT", "MASTER", "MUSIC", "EFFECTS"};
    const float values[] = {
        settings.master_volume,
        settings.music_volume,
        settings.effects_volume
    };
    for (int row = 1; row < 4; ++row) {
        draw_text(renderer, target, 32, row_y[row], labels[row], {245, 245, 226, 255}, 2);
        SDL_SetRenderDrawColor(renderer, 55, 67, 91, 255);
        auto bar_background = scaled_rect(target, 122, row_y[row] + 1, 70, 8);
        SDL_RenderFillRect(renderer, &bar_background);
        SDL_SetRenderDrawColor(renderer, 248, 192, 65, 255);
        auto bar = scaled_rect(
            target, 122, row_y[row] + 1,
            static_cast<int>(70.0f * values[row - 1]), 8);
        SDL_RenderFillRect(renderer, &bar);
        draw_text(
            renderer,
            target,
            198,
            row_y[row],
            std::to_string(static_cast<int>(std::round(values[row - 1] * 100.0f))),
            {255, 247, 185, 255},
            1);
    }

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    const auto selected = scaled_rect(target, 26, row_y[settings.selected_row] - 3, 204, 20);
    SDL_RenderDrawRect(renderer, &selected);
    draw_text(renderer, target, 31, 177, "ARROWS SELECT CHANGE", {220, 229, 244, 255}, 1);
    draw_text(renderer, target, 42, 190, "F1 OR ESC RESUME", {220, 229, 244, 255}, 1);
    if (!settings.status.empty()) {
        draw_text(renderer, target, 24, 218, settings.status, {255, 170, 140, 255}, 1);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}
#endif

SDL_Rect game_viewport(SDL_Renderer* renderer, bool widescreen)
{
    int width = 0;
    int height = 0;
    if (SDL_GetRendererOutputSize(renderer, &width, &height) != 0) {
        throw std::runtime_error(std::string("cannot query display size: ") + SDL_GetError());
    }

    const double aspect = widescreen ? 16.0 / 9.0 : 4.0 / 3.0;
    int viewport_width = width;
    int viewport_height = static_cast<int>(viewport_width / aspect);
    if (viewport_height > height) {
        viewport_height = height;
        viewport_width = static_cast<int>(viewport_height * aspect);
    }
    return {
        (width - viewport_width) / 2,
        (height - viewport_height) / 2,
        viewport_width,
        viewport_height
    };
}

void apply_audio_settings(NES::Emulator& emulator, const Settings& settings)
{
    emulator.SetAudioVolumes(
        settings.master_volume,
        settings.music_volume,
        settings.effects_volume);
}

class EmulatorPauseGuard {
public:
    explicit EmulatorPauseGuard(NES::Emulator& emulator)
        : m_emulator(emulator)
        , m_resume_after_scope(!emulator.IsPaused())
    {
        if (m_resume_after_scope) {
            m_emulator.TogglePause();
        }
    }

    ~EmulatorPauseGuard()
    {
        if (m_resume_after_scope) {
            m_emulator.TogglePause();
        }
    }

    EmulatorPauseGuard(const EmulatorPauseGuard&) = delete;
    EmulatorPauseGuard& operator=(const EmulatorPauseGuard&) = delete;

private:
    NES::Emulator& m_emulator;
    bool m_resume_after_scope;
};

#ifndef _WIN32
void adjust_setting(
    Settings& settings,
    NES::Emulator& emulator,
    SDL_Window* window,
    int direction)
{
    if (settings.selected_row == 0) {
        settings.widescreen = direction > 0;
        emulator.SetWidescreen(settings.widescreen);
        const Uint32 flags = SDL_GetWindowFlags(window);
        if ((flags & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0) {
            SDL_SetWindowSize(window,
                settings.widescreen ? 960 : 768,
                settings.widescreen ? 540 : 576);
        }
    } else {
        float* value = nullptr;
        if (settings.selected_row == 1) {
            value = &settings.master_volume;
        } else if (settings.selected_row == 2) {
            value = &settings.music_volume;
        } else {
            value = &settings.effects_volume;
        }
        *value = std::clamp(*value + direction * 0.05f, 0.0f, 1.0f);
        apply_audio_settings(emulator, settings);
    }

    try {
        save_settings(settings);
        settings.status.clear();
    } catch (const std::exception& error) {
        settings.status = "SETTINGS NOT SAVED";
        std::cerr << error.what() << '\n';
    }
}
#endif

#ifdef _WIN32
struct NativeSettingsDialog {
    HWND window = nullptr;
    HWND game_window = nullptr;
    SDL_Window* sdl_window = nullptr;
    Settings* settings = nullptr;
    NES::Emulator* emulator = nullptr;
};

constexpr wchar_t kSettingsWindowClass[] = L"ExcitebikePCSettingsWindow";
constexpr int kAspectControl = 1001;
constexpr int kMasterControl = 1002;
constexpr int kMusicControl = 1003;
constexpr int kEffectsControl = 1004;
constexpr int kCloseControl = 1005;
constexpr int kMasterValueControl = 1012;
constexpr int kMusicValueControl = 1013;
constexpr int kEffectsValueControl = 1014;

HWND create_settings_control(
    HWND parent,
    const wchar_t* class_name,
    const wchar_t* text,
    DWORD style,
    int x,
    int y,
    int width,
    int height,
    int id)
{
    HWND control = CreateWindowExW(
        0,
        class_name,
        text,
        WS_CHILD | WS_VISIBLE | style,
        x,
        y,
        width,
        height,
        parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr),
        nullptr);
    if (control == nullptr) {
        throw std::runtime_error("Windows could not create a settings control");
    }
    return control;
}

void set_dialog_volume_label(HWND dialog, int id, float value)
{
    const int percent = static_cast<int>(std::round(value * 100.0f));
    const auto text = std::to_wstring(percent) + L"%";
    SetWindowTextW(GetDlgItem(dialog, id), text.c_str());
}

void persist_dialog_settings(NativeSettingsDialog& context)
{
    try {
        save_settings(*context.settings);
    } catch (const std::exception& error) {
        const std::wstring message(error.what(), error.what() + std::char_traits<char>::length(error.what()));
        MessageBoxW(
            context.window,
            message.c_str(),
            L"Excitebike settings",
            MB_OK | MB_ICONERROR);
    }
}

void apply_dialog_aspect(NativeSettingsDialog& context)
{
    if (!context.settings->widescreen) {
        context.emulator->SetWidescreen(false);
        const Uint32 flags = SDL_GetWindowFlags(context.sdl_window);
        if ((flags & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0) {
            SDL_SetWindowSize(context.sdl_window, 768, 576);
        }
        return;
    }

    context.emulator->SetWidescreen(true);
    const Uint32 flags = SDL_GetWindowFlags(context.sdl_window);
    if ((flags & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0) {
        SDL_SetWindowSize(context.sdl_window, 960, 540);
    }
}

LRESULT CALLBACK settings_window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    auto* context = reinterpret_cast<NativeSettingsDialog*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        context = static_cast<NativeSettingsDialog*>(create->lpCreateParams);
        context->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(context));
    }
    if (context == nullptr) {
        return DefWindowProcW(window, message, wparam, lparam);
    }

    switch (message) {
    case WM_CREATE:
        try {
            create_settings_control(
                window, L"STATIC", L"Display mode", SS_LEFT,
                24, 24, 120, 24, 0);
            const auto aspect = create_settings_control(
                window, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                150, 20, 290, 180, kAspectControl);
            SendMessageW(aspect, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(L"Original 4:3"));
            SendMessageW(aspect, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(L"16:9 expanded"));
            SendMessageW(
                aspect,
                CB_SETCURSEL,
                context->settings->widescreen ? 1 : 0,
                0);

            create_settings_control(
                window, L"STATIC", L"Master volume", SS_LEFT,
                24, 82, 120, 24, 0);
            create_settings_control(
                window, TRACKBAR_CLASSW, L"",
                TBS_AUTOTICKS | TBS_HORZ | WS_TABSTOP,
                150, 72, 230, 36, kMasterControl);
            create_settings_control(
                window, L"STATIC", L"",
                SS_RIGHT, 388, 78, 52, 24, kMasterValueControl);

            create_settings_control(
                window, L"STATIC", L"Music volume", SS_LEFT,
                24, 142, 120, 24, 0);
            create_settings_control(
                window, TRACKBAR_CLASSW, L"",
                TBS_AUTOTICKS | TBS_HORZ | WS_TABSTOP,
                150, 132, 230, 36, kMusicControl);
            create_settings_control(
                window, L"STATIC", L"",
                SS_RIGHT, 388, 138, 52, 24, kMusicValueControl);

            create_settings_control(
                window, L"STATIC", L"Sound effects", SS_LEFT,
                24, 202, 120, 24, 0);
            create_settings_control(
                window, TRACKBAR_CLASSW, L"",
                TBS_AUTOTICKS | TBS_HORZ | WS_TABSTOP,
                150, 192, 230, 36, kEffectsControl);
            create_settings_control(
                window, L"STATIC", L"",
                SS_RIGHT, 388, 198, 52, 24, kEffectsValueControl);

            for (const int id : {kMasterControl, kMusicControl, kEffectsControl}) {
                const HWND slider = GetDlgItem(window, id);
                SendMessageW(slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            }
            SendMessageW(
                GetDlgItem(window, kMasterControl), TBM_SETPOS, TRUE,
                static_cast<LPARAM>(std::round(context->settings->master_volume * 100.0f)));
            SendMessageW(
                GetDlgItem(window, kMusicControl), TBM_SETPOS, TRUE,
                static_cast<LPARAM>(std::round(context->settings->music_volume * 100.0f)));
            SendMessageW(
                GetDlgItem(window, kEffectsControl), TBM_SETPOS, TRUE,
                static_cast<LPARAM>(std::round(context->settings->effects_volume * 100.0f)));
            set_dialog_volume_label(
                window, kMasterValueControl, context->settings->master_volume);
            set_dialog_volume_label(
                window, kMusicValueControl, context->settings->music_volume);
            set_dialog_volume_label(
                window, kEffectsValueControl, context->settings->effects_volume);
            create_settings_control(
                window, L"BUTTON", L"Close",
                WS_TABSTOP | BS_DEFPUSHBUTTON,
                350, 270, 94, 30, kCloseControl);
        } catch (const std::exception& error) {
            MessageBoxA(window, error.what(), "Excitebike settings", MB_OK | MB_ICONERROR);
            return -1;
        }
        return 0;

    case WM_COMMAND:
        if (LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(window);
            return 0;
        }
        if (LOWORD(wparam) == kCloseControl) {
            DestroyWindow(window);
            return 0;
        }
        if (LOWORD(wparam) == kAspectControl && HIWORD(wparam) == CBN_SELCHANGE) {
            const auto selection = SendMessageW(
                GetDlgItem(window, kAspectControl), CB_GETCURSEL, 0, 0);
            context->settings->widescreen = selection == 1;
            apply_dialog_aspect(*context);
            persist_dialog_settings(*context);
            return 0;
        }
        break;

    case WM_HSCROLL: {
        const auto control_id = GetDlgCtrlID(reinterpret_cast<HWND>(lparam));
        const int position = static_cast<int>(SendMessageW(
            reinterpret_cast<HWND>(lparam), TBM_GETPOS, 0, 0));
        const float value = static_cast<float>(position) / 100.0f;
        int label_id = 0;
        if (control_id == kMasterControl) {
            context->settings->master_volume = value;
            label_id = kMasterValueControl;
        } else if (control_id == kMusicControl) {
            context->settings->music_volume = value;
            label_id = kMusicValueControl;
        } else if (control_id == kEffectsControl) {
            context->settings->effects_volume = value;
            label_id = kEffectsValueControl;
        } else {
            break;
        }
        set_dialog_volume_label(window, label_id, value);
        apply_audio_settings(*context->emulator, *context->settings);
        if (LOWORD(wparam) != TB_THUMBTRACK) {
            persist_dialog_settings(*context);
        }
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE) {
            DestroyWindow(window);
            return 0;
        }
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void show_native_settings(SDL_Window* sdl_window, NES::Emulator& emulator, Settings& settings)
{
    EmulatorPauseGuard pause(emulator);
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(sdl_window, &info) != SDL_TRUE) {
        throw std::runtime_error(
            std::string("cannot access the Windows game window: ") + SDL_GetError());
    }

    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES};
    if (InitCommonControlsEx(&controls) == FALSE) {
        throw std::runtime_error("Windows could not initialize the settings sliders");
    }

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = settings_window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    window_class.lpszClassName = kSettingsWindowClass;
    if (RegisterClassExW(&window_class) == 0 &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::runtime_error("Windows could not register the settings window");
    }

    NativeSettingsDialog context{
        nullptr, info.info.win.window, sdl_window, &settings, &emulator};
    HWND dialog = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT,
        kSettingsWindowClass,
        L"Excitebike - Settings",
        WS_CAPTION | WS_SYSMENU | WS_POPUP,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        480,
        350,
        context.game_window,
        nullptr,
        instance,
        &context);
    if (dialog == nullptr) {
        throw std::runtime_error("Windows could not open the settings window");
    }

    RECT parent_rect{};
    RECT dialog_rect{};
    GetWindowRect(context.game_window, &parent_rect);
    GetWindowRect(dialog, &dialog_rect);
    SetWindowPos(
        dialog,
        HWND_TOP,
        parent_rect.left + (parent_rect.right - parent_rect.left -
            (dialog_rect.right - dialog_rect.left)) / 2,
        parent_rect.top + (parent_rect.bottom - parent_rect.top -
            (dialog_rect.bottom - dialog_rect.top)) / 2,
        0,
        0,
        SWP_NOSIZE | SWP_SHOWWINDOW);

    EnableWindow(context.game_window, FALSE);
    SetForegroundWindow(dialog);
    MSG message{};
    while (IsWindow(dialog)) {
        const BOOL received = GetMessageW(&message, nullptr, 0, 0);
        if (received <= 0) {
            if (received == 0) {
                PostQuitMessage(static_cast<int>(message.wParam));
            }
            break;
        }
        if (!IsDialogMessageW(dialog, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (IsWindow(dialog)) {
        DestroyWindow(dialog);
    }
    EnableWindow(context.game_window, TRUE);
    SetForegroundWindow(context.game_window);
}

#endif

std::filesystem::path choose_track_file(
    NES::Emulator& emulator,
    SDL_Window* window,
    bool save)
{
#ifdef _WIN32
    EmulatorPauseGuard pause(emulator);
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(window, &info) != SDL_TRUE) {
        throw std::runtime_error(
            std::string("cannot access the Windows game window: ") + SDL_GetError());
    }

    const auto initial_directory = tracks_directory();
    std::array<wchar_t, 32768> filename{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = info.info.win.window;
    dialog.lpstrFilter =
        L"Excitebike tracks (*.ebtrack)\0*.ebtrack\0All files (*.*)\0*.*\0\0";
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = static_cast<DWORD>(filename.size());
    dialog.lpstrInitialDir = initial_directory.c_str();
    dialog.lpstrDefExt = L"ebtrack";
    dialog.lpstrTitle = save ? L"Save Excitebike Design" : L"Load Excitebike Design";
    dialog.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
        (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);

    const BOOL chosen = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
    if (chosen == FALSE) {
        const DWORD error = CommDlgExtendedError();
        if (error != 0) {
            throw std::runtime_error(
                "Windows file dialog failed (error " + std::to_string(error) + ")");
        }
        return {};
    }
    return std::filesystem::path(filename.data());
#else
    (void)emulator;
    (void)window;
    (void)save;
    throw std::runtime_error("native track dialogs are only available on Windows");
#endif
}

void show_track_message(SDL_Window* window, const std::string& message, bool warning)
{
#ifdef _WIN32
    std::wstring wide_message(message.begin(), message.end());
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    HWND owner = nullptr;
    if (SDL_GetWindowWMInfo(window, &info) == SDL_TRUE) {
        owner = info.info.win.window;
    }
    MessageBoxW(
        owner,
        wide_message.c_str(),
        L"Excitebike track file",
        MB_OK | (warning ? MB_ICONWARNING : MB_ICONERROR));
#else
    (void)window;
    (void)warning;
    std::cerr << message << '\n';
#endif
}

void install_track_file_hook(NES::Emulator& emulator, SDL_Window* window)
{
    emulator.SetInstructionHook([window](NES::Emulator& game, NES::Address address) {
        if (address == 0xC6C8) {
            try {
                const auto path = choose_track_file(game, window, true);
                if (!path.empty()) {
                    nes_track_file::GameRecord game_record{};
                    nes_track_file::CourseData course_data{};
                    for (std::size_t index = 0; index < game_record.size(); ++index) {
                        game_record[index] = game.ReadCpuMemory(
                            static_cast<NES::Address>(0x0060 + index));
                    }
                    for (std::size_t index = 0; index < course_data.size(); ++index) {
                        course_data[index] = game.ReadCpuMemory(
                            static_cast<NES::Address>(0x05E0 + index));
                    }
                    nes_track_file::save(path, game_record, course_data);
                }
            } catch (const std::exception& error) {
                show_track_message(window, error.what(), false);
            }
            game.ReturnFromSubroutine(false);
            return true;
        }

        if (address != 0xC792) {
            return false;
        }

        const auto transfer_size = game.ReadCpuMemory(0x000D);
        if (transfer_size == 0x40) {
            try {
                const auto path = choose_track_file(game, window, false);
                if (path.empty()) {
                    game.ReturnFromSubroutine(true);
                    game.ReturnFromSubroutine(false);
                    return true;
                }

                const auto track = nes_track_file::load(path);
                nes_track_file::restore_to_memory(
                    track,
                    [&game](std::uint16_t address, std::uint8_t value) {
                        game.WriteCpuMemory(static_cast<NES::Address>(address), value);
                    });
                if (!track.has_course_data) {
                    show_track_message(
                        window,
                        "This older file contains only the game record, not the full "
                        "track layout. Save the design again with this version to include it.",
                        true);
                }
                game.ReturnFromSubroutine(false);
                return true;
            } catch (const std::exception& error) {
                show_track_message(window, error.what(), false);
                game.ReturnFromSubroutine(true);
                game.ReturnFromSubroutine(false);
                return true;
            }
        }

        if (transfer_size == 0) {
            game.ReturnFromSubroutine(false);
            return true;
        }
        return false;
    });
}

int run_rom_smoke_test(const std::filesystem::path& rom_path)
{
    NES::Emulator emulator(rom_path, false);
    for (int frame = 0; frame < 120; ++frame) {
        emulator.RunFrame();
    }

    const NES::Byte* pixels = emulator.GetScreenData();
    if (pixels == nullptr) {
        std::cerr << "NES emulator produced no frame buffer.\n";
        return 1;
    }

    const auto count_colors = [pixels](std::size_t first_x, std::size_t end_x) {
        std::set<std::uint32_t> colors;
        for (std::size_t y = 0; y < NES::NES_HEIGHT; ++y) {
            for (std::size_t x = first_x; x < end_x; ++x) {
                const std::size_t offset =
                    (y * NES::NES_RENDER_WIDTH + x) * 4;
                const std::uint32_t color =
                    (static_cast<std::uint32_t>(pixels[offset]) << 16) |
                    (static_cast<std::uint32_t>(pixels[offset + 1]) << 8) |
                    static_cast<std::uint32_t>(pixels[offset + 2]);
                colors.insert(color);
            }
        }
        return colors.size();
    };
    const auto region_has_visible_pixels = [pixels](
                                                std::size_t first_x,
                                                std::size_t end_x,
                                                std::size_t first_y = 0,
                                                std::size_t end_y = NES::NES_HEIGHT) {
        for (std::size_t y = first_y; y < end_y; ++y) {
            for (std::size_t x = first_x; x < end_x; ++x) {
                const std::size_t offset =
                    (y * NES::NES_RENDER_WIDTH + x) * 4;
                if (pixels[offset] != 0 || pixels[offset + 1] != 0 ||
                    pixels[offset + 2] != 0) {
                    return true;
                }
            }
        }
        return false;
    };

    const auto original_colors = count_colors(0, NES::NES_WIDTH);
    if (original_colors < 4) {
        std::cerr << "Excitebike ROM booted, but rendered only " << original_colors
                  << " distinct colors.\n";
        return 1;
    }

    emulator.SetWidescreen(true);
    emulator.RunFrame();
    emulator.RunFrame();

    const auto wide_colors = count_colors(0, NES::NES_RENDER_WIDTH);
    if (wide_colors < 4) {
        std::cerr << "Widescreen PPU mode rendered only " << wide_colors
                  << " distinct colors.\n";
        return 1;
    }
    if (!region_has_visible_pixels(195, NES::NES_RENDER_WIDTH, 144, NES::NES_HEIGHT)) {
        std::cerr << "Widescreen content is missing in the lower-right game area.\n";
        return 1;
    }

    emulator.SetPauseMenuSelection(1);
    const NES::Byte* pause_screen = emulator.GetScreenData();
    std::size_t changed_pause_pixels = 0;
    for (std::size_t index = 0; index < NES::NES_RENDER_WIDTH * NES::NES_HEIGHT * 4; index += 4) {
        if (pause_screen[index] != pixels[index] ||
            pause_screen[index + 1] != pixels[index + 1] ||
            pause_screen[index + 2] != pixels[index + 2]) {
            ++changed_pause_pixels;
        }
    }
    bool game_font_visible = false;
    for (std::size_t y = 119; y < 127; ++y) {
        for (std::size_t x = 101; x < 197; ++x) {
            const std::size_t index = (y * NES::NES_RENDER_WIDTH + x) * 4;
            game_font_visible |=
                pause_screen[index] == 0xFF &&
                pause_screen[index + 1] == 0xFE &&
                pause_screen[index + 2] == 0xFF;
        }
    }
    emulator.SetPauseMenuSelection(-1);
    if (changed_pause_pixels < 1000 || !game_font_visible) {
        std::cerr << "The PPU pause menu did not render over the game frame.\n";
        return 1;
    }

    bool restart_setup_reached = false;
    emulator.SetInstructionHook([&](NES::Emulator&, NES::Address address) {
        restart_setup_reached |= address == 0xC875;
        return false;
    });
    emulator.WriteCpuMemory(0x03B1, 1);
    emulator.WriteCpuMemory(0x03B2, 1);
    emulator.RestartRace();
    for (int frame = 0; frame < 120 && !restart_setup_reached; ++frame) {
        emulator.RunFrame();
    }
    if (emulator.IsGamePaused() || !restart_setup_reached) {
        std::cerr << "Restart Race did not re-enter the ROM's race setup state ("
                  << static_cast<int>(emulator.ReadCpuMemory(0x0040)) << ", "
                  << static_cast<int>(emulator.ReadCpuMemory(0x0041)) << ").\n";
        return 1;
    }
    if (!region_has_visible_pixels(0, 42) ||
        !region_has_visible_pixels(298, 341)) {
        std::cerr << "Widescreen mode did not render expanded game content.\n";
        return 1;
    }

    bool reset_passed_startup_vblank = false;
    emulator.SetInstructionHook([&](NES::Emulator&, NES::Address address) {
        reset_passed_startup_vblank |= address == 0xC19C;
        return false;
    });
    emulator.Reset();
    for (int frame = 0; frame < 120; ++frame) {
        emulator.RunFrame();
    }
    const auto reset_colors = count_colors(0, NES::NES_RENDER_WIDTH);
    if (!reset_passed_startup_vblank) {
        std::cerr << "Reset did not pass the ROM's startup VBlank waits.\n";
        return 1;
    }
    if (reset_colors < 4) {
        std::cerr << "Reset returned to a screen with only " << reset_colors
                  << " distinct colors.\n";
        return 1;
    }

    std::cout << "Excitebike rendered 4:3 and expanded 16:9 modes, then reset; "
              << wide_colors << " colors in widescreen.\n";
    return 0;
}

bool controller_button(SDL_GameController* controller, SDL_GameControllerButton button)
{
    return controller != nullptr && SDL_GameControllerGetButton(controller, button) != 0;
}

void update_controller(NES::Emulator& emulator, SDL_GameController* controller)
{
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    NES::Byte buttons = 0;
    const auto set_button = [&buttons](NES::Controller::Button button, bool pressed) {
        if (pressed) {
            buttons |= static_cast<NES::Byte>(1u << static_cast<unsigned>(button));
        }
    };

    set_button(NES::Controller::Button::A,
        keys[SDL_SCANCODE_Z] || controller_button(controller, SDL_CONTROLLER_BUTTON_A));
    set_button(NES::Controller::Button::B,
        keys[SDL_SCANCODE_X] || controller_button(controller, SDL_CONTROLLER_BUTTON_X));
    set_button(NES::Controller::Button::SELECT,
        keys[SDL_SCANCODE_RSHIFT] || controller_button(controller, SDL_CONTROLLER_BUTTON_BACK));
    set_button(NES::Controller::Button::START,
        keys[SDL_SCANCODE_RETURN] || controller_button(controller, SDL_CONTROLLER_BUTTON_START));
    set_button(NES::Controller::Button::UP,
        keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W] ||
        controller_button(controller, SDL_CONTROLLER_BUTTON_DPAD_UP));
    set_button(NES::Controller::Button::DOWN,
        keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S] ||
        controller_button(controller, SDL_CONTROLLER_BUTTON_DPAD_DOWN));
    set_button(NES::Controller::Button::LEFT,
        keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A] ||
        controller_button(controller, SDL_CONTROLLER_BUTTON_DPAD_LEFT));
    set_button(NES::Controller::Button::RIGHT,
        keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D] ||
        controller_button(controller, SDL_CONTROLLER_BUTTON_DPAD_RIGHT));

    emulator.SetController1State(buttons);
}

} // namespace

int main(int argc, char** argv)
{
    const bool smoke_test = argc == 2 && std::string(argv[1]) == "--smoke-test";
    const bool explicit_rom = argc == 3 && std::string(argv[1]) == "--rom";
    if (argc > 1 && !smoke_test && !explicit_rom) {
        std::cerr << "Usage: excitebike_pc [--rom path] [--smoke-test]\n";
        return 2;
    }

    try {
        const auto rom_path =
            explicit_rom ? std::filesystem::absolute(path_from_utf8(argv[2]))
                         : default_rom_path();
        if (smoke_test) {
            return run_rom_smoke_test(rom_path);
        }

        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
            throw std::runtime_error(std::string("SDL initialization failed: ") + SDL_GetError());
        }
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

        Settings settings;
        load_settings(settings);
        auto emulator = std::make_unique<NES::Emulator>(rom_path);
        apply_audio_settings(*emulator, settings);
        emulator->SetWidescreen(settings.widescreen);

        SDL_Window* window = SDL_CreateWindow(
            "Excitebike - F1 settings - F11 fullscreen - Esc quit",
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            settings.widescreen ? 960 : 768,
            settings.widescreen ? 540 : 576,
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
        if (window == nullptr) {
            throw std::runtime_error(std::string("SDL window creation failed: ") + SDL_GetError());
        }

        SDL_Renderer* renderer = SDL_CreateRenderer(
            window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (renderer == nullptr) {
            renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        }
        if (renderer == nullptr) {
            const std::string error = SDL_GetError();
            SDL_DestroyWindow(window);
            throw std::runtime_error("SDL renderer creation failed: " + error);
        }

        SDL_Texture* texture = SDL_CreateTexture(
            renderer,
            SDL_PIXELFORMAT_RGBA32,
            SDL_TEXTUREACCESS_STREAMING,
            NES::NES_RENDER_WIDTH,
            NES::NES_HEIGHT);
        if (texture == nullptr) {
            const std::string error = SDL_GetError();
            SDL_DestroyRenderer(renderer);
            SDL_DestroyWindow(window);
            throw std::runtime_error("SDL texture creation failed: " + error);
        }
        install_track_file_hook(*emulator, window);

        SDL_GameController* controller = nullptr;
        for (int index = 0; index < SDL_NumJoysticks(); ++index) {
            if (SDL_IsGameController(index)) {
                controller = SDL_GameControllerOpen(index);
                if (controller != nullptr) {
                    break;
                }
            }
        }

#ifndef _WIN32
        bool settings_open = false;
#endif
        bool running = true;
        int pause_selection = 0;
        while (running) {
            bool resume_game_with_start = false;
            bool pause_action_consumed = false;
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) {
                    running = false;
                } else if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
                    const auto key = event.key.keysym.sym;
                    if (emulator->IsGamePaused() &&
                        (key == SDLK_UP || key == SDLK_w)) {
                        pause_selection = (pause_selection + 2) % 3;
                    } else if (emulator->IsGamePaused() &&
                               (key == SDLK_DOWN || key == SDLK_s)) {
                        pause_selection = (pause_selection + 1) % 3;
                    } else if (emulator->IsGamePaused() &&
                               (key == SDLK_RETURN || key == SDLK_SPACE ||
                                key == SDLK_z)) {
                        pause_action_consumed = true;
                        if (pause_selection == 0) {
                            resume_game_with_start = true;
                        } else if (pause_selection == 1) {
                            emulator->RestartRace();
                            pause_selection = 0;
                        } else {
                            emulator->Reset();
                            pause_selection = 0;
                        }
                    } else if (key == SDLK_ESCAPE) {
#ifndef _WIN32
                        if (settings_open) {
                            settings_open = false;
                        } else {
                            running = false;
                        }
#else
                        running = false;
#endif
                    } else if (key == SDLK_BACKSPACE && emulator->IsGamePaused()) {
                        emulator->Reset();
                        pause_selection = 0;
                        pause_action_consumed = true;
                    } else if (key == SDLK_F1) {
#ifdef _WIN32
                        show_native_settings(window, *emulator, settings);
#else
                        settings_open = !settings_open;
                        settings.selected_row = 0;
#endif
                    } else if (key == SDLK_F11) {
                        const Uint32 flags = SDL_GetWindowFlags(window);
                        SDL_SetWindowFullscreen(window,
                            (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0
                                ? 0
                                : SDL_WINDOW_FULLSCREEN_DESKTOP);
#ifndef _WIN32
                    } else if (settings_open && (key == SDLK_UP || key == SDLK_DOWN)) {
                        const int delta = key == SDLK_UP ? -1 : 1;
                        settings.selected_row =
                            (settings.selected_row + delta + 4) % 4;
                    } else if (settings_open && (key == SDLK_LEFT || key == SDLK_RIGHT)) {
                        adjust_setting(
                            settings, *emulator, window, key == SDLK_RIGHT ? 1 : -1);
                    } else if (settings_open && key == SDLK_HOME) {
                        if (settings.selected_row > 0) {
                            settings.selected_row = std::clamp(settings.selected_row, 1, 3);
                            adjust_setting(settings, *emulator, window, -20);
                        } else {
                            adjust_setting(settings, *emulator, window, -1);
                        }
                    } else if (settings_open && key == SDLK_END) {
                        if (settings.selected_row > 0) {
                            settings.selected_row = std::clamp(settings.selected_row, 1, 3);
                            adjust_setting(settings, *emulator, window, 20);
                        } else {
                            adjust_setting(settings, *emulator, window, 1);
                        }
#endif
                    }
                } else if (event.type == SDL_CONTROLLERBUTTONDOWN &&
                           emulator->IsGamePaused()) {
                    if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) {
                        pause_selection = (pause_selection + 2) % 3;
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                        pause_selection = (pause_selection + 1) % 3;
                    } else if (event.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                        pause_action_consumed = true;
                        if (pause_selection == 0) {
                            resume_game_with_start = true;
                        } else if (pause_selection == 1) {
                            emulator->RestartRace();
                            pause_selection = 0;
                        } else {
                            emulator->Reset();
                            pause_selection = 0;
                        }
                    }
                } else if (event.type == SDL_CONTROLLERDEVICEADDED && controller == nullptr) {
                    controller = SDL_GameControllerOpen(event.cdevice.which);
                } else if (event.type == SDL_CONTROLLERDEVICEREMOVED &&
                           controller != nullptr &&
                           SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) ==
                               event.cdevice.which) {
                    SDL_GameControllerClose(controller);
                    controller = nullptr;
                }
            }

#ifndef _WIN32
            if (settings_open) {
                emulator->SetController1State(0);
            } else if (pause_action_consumed) {
                emulator->SetController1State(
                    resume_game_with_start
                        ? static_cast<NES::Byte>(
                              1u << static_cast<unsigned>(NES::Controller::Button::START))
                        : 0);
                emulator->Update();
            } else if (emulator->IsGamePaused()) {
                emulator->SetController1State(0);
                emulator->Update();
            } else {
                update_controller(*emulator, controller);
                emulator->Update();
            }
#else
            if (pause_action_consumed) {
                emulator->SetController1State(
                    resume_game_with_start
                        ? static_cast<NES::Byte>(
                              1u << static_cast<unsigned>(NES::Controller::Button::START))
                        : 0);
            } else if (emulator->IsGamePaused()) {
                emulator->SetController1State(0);
            } else {
                update_controller(*emulator, controller);
            }
            emulator->Update();
#endif

            emulator->SetPauseMenuSelection(
                emulator->IsGamePaused() ? pause_selection : -1);
            SDL_UpdateTexture(
                texture,
                nullptr,
                emulator->GetScreenData(),
                NES::NES_RENDER_WIDTH * 4);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            const auto viewport = game_viewport(renderer, settings.widescreen);
            SDL_Rect source{
                0,
                0,
                settings.widescreen ? NES::NES_RENDER_WIDTH : NES::NES_WIDTH,
                NES::NES_HEIGHT};
            SDL_RenderCopy(renderer, texture, &source, &viewport);
#ifndef _WIN32
            if (settings_open) {
                draw_settings(renderer, viewport, settings);
            }
#endif
            SDL_RenderPresent(renderer);
            SDL_Delay(1);
        }

        if (controller != nullptr) {
            SDL_GameControllerClose(controller);
        }
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    } catch (const std::exception& error) {
        SDL_Quit();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
