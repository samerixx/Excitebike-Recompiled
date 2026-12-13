#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "Core/Emulator.hpp"
#include "Utils/Constants.hpp"
#include "game/track.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

constexpr int kEditorWidth = NES::NES_WIDTH;
constexpr int kEditorHeight = NES::NES_HEIGHT;
constexpr int kEditorGridX = 8;
constexpr int kEditorGridWidth = kEditorWidth - 16;

struct TrackEditor {
    game::Track track = game::make_default_track();
    int selected_section = 0;
    bool active = false;
    bool editing_name = false;
    std::string previous_track_name;
    std::string status;
    int status_frames = 0;
};

using Glyph = std::array<std::uint8_t, 5>;

std::filesystem::path path_from_utf8(const char* text)
{
    const auto* utf8 = reinterpret_cast<const char8_t*>(text);
    return std::filesystem::path(std::u8string(utf8));
}

Glyph glyph_for(char character)
{
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(character)))) {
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

void draw_text(SDL_Renderer* renderer, int x, int y, const std::string& text, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (const char character : text) {
        const auto glyph = glyph_for(character);
        for (int row = 0; row < 5; ++row) {
            for (int column = 0; column < 3; ++column) {
                if ((glyph[row] & (1U << (2 - column))) != 0) {
                    SDL_Rect pixel{x + column, y + row, 1, 1};
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
        x += 4;
    }
}

std::filesystem::path tracks_directory()
{
    char* preference_path = SDL_GetPrefPath("Excitebike", "ExcitebikePC");
    if (preference_path == nullptr) {
        throw std::runtime_error(std::string("cannot locate user data folder: ") + SDL_GetError());
    }
    std::filesystem::path directory;
    try {
        directory = path_from_utf8(preference_path) / "tracks";
    } catch (...) {
        SDL_free(preference_path);
        throw;
    }
    SDL_free(preference_path);
    return directory;
}

std::filesystem::path track_path(const game::Track& track)
{
    std::string filename;
    filename.reserve(track.name.size());
    bool last_was_dash = false;
    for (const unsigned char character : track.name) {
        if (character == ' ') {
            if (!last_was_dash) {
                filename.push_back('-');
                last_was_dash = true;
            }
        } else {
            filename.push_back(static_cast<char>(std::tolower(character)));
            last_was_dash = character == '-';
        }
    }
    return tracks_directory() / (filename + ".ebtrack");
}

void show_editor_status(TrackEditor& editor, const std::string& message)
{
    editor.status = message;
    editor.status_frames = 300;
}

void save_track(TrackEditor& editor)
{
    const auto path = track_path(editor.track);
    game::save_track_file(path, editor.track);
    show_editor_status(editor, "SAVED " + path.filename().string() + " - SEE F3");
}

void load_track(TrackEditor& editor, const std::filesystem::path& path)
{
    auto loaded = game::load_track_file(path);
    editor.track = std::move(loaded);
    editor.selected_section = std::clamp(
        editor.selected_section,
        0,
        static_cast<int>(editor.track.sections.size()) - 1);
    show_editor_status(editor, "LOADED " + path.filename().string());
}

void open_tracks_folder()
{
    const auto directory = tracks_directory();
    std::filesystem::create_directories(directory);
#ifdef _WIN32
    const auto result = reinterpret_cast<std::intptr_t>(
        ShellExecuteW(nullptr, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (result <= 32) {
        throw std::runtime_error("Windows could not open the tracks folder");
    }
#else
    throw std::runtime_error("opening the tracks folder is only supported on Windows");
#endif
}

void cycle_obstacle(TrackEditor& editor)
{
    auto& obstacle =
        editor.track.sections[static_cast<std::size_t>(editor.selected_section)].obstacle;
    obstacle = static_cast<game::Obstacle>((static_cast<unsigned>(obstacle) + 1U) % 4U);
}

void adjust_elevation(TrackEditor& editor, int change)
{
    auto& elevation =
        editor.track.sections[static_cast<std::size_t>(editor.selected_section)].elevation;
    elevation = static_cast<std::int8_t>(
        std::clamp(static_cast<int>(elevation) + change, -2, 2));
}

void begin_track_name_edit(TrackEditor& editor)
{
    editor.previous_track_name = editor.track.name;
    editor.track.name.clear();
    editor.editing_name = true;
    SDL_StartTextInput();
    show_editor_status(editor, "TYPE NAME - ENTER TO FINISH");
}

void end_track_name_edit(TrackEditor& editor, bool cancel)
{
    if (cancel || editor.track.name.empty()) {
        editor.track.name = editor.previous_track_name.empty()
            ? "CUSTOM TRACK"
            : editor.previous_track_name;
    }
    editor.previous_track_name.clear();
    editor.editing_name = false;
    SDL_StopTextInput();
}

void handle_editor_text(TrackEditor& editor, const SDL_TextInputEvent& input)
{
    if (!editor.editing_name || editor.track.name.size() >= 32) {
        return;
    }
    for (const unsigned char character : std::string(input.text)) {
        if (editor.track.name.size() >= 32) {
            break;
        }
        if (std::isalnum(character) || character == ' ' || character == '-' || character == '_') {
            editor.track.name.push_back(static_cast<char>(character));
        }
    }
}

void handle_editor_key(TrackEditor& editor, const SDL_KeyboardEvent& key)
{
    if (key.repeat != 0) {
        return;
    }
    if (editor.editing_name) {
        if (key.keysym.sym == SDLK_BACKSPACE && !editor.track.name.empty()) {
            editor.track.name.pop_back();
        } else if (key.keysym.sym == SDLK_RETURN || key.keysym.sym == SDLK_KP_ENTER) {
            end_track_name_edit(editor, false);
        } else if (key.keysym.sym == SDLK_ESCAPE) {
            end_track_name_edit(editor, true);
        }
        return;
    }

    const bool control = (key.keysym.mod & KMOD_CTRL) != 0;
    try {
        if (control && key.keysym.sym == SDLK_s) {
            save_track(editor);
            return;
        }
        if (control && key.keysym.sym == SDLK_o) {
            const auto path = track_path(editor.track);
            if (std::filesystem::exists(path)) {
                load_track(editor, path);
            } else {
                show_editor_status(editor, "DROP AN EBTRACK FILE TO LOAD");
            }
            return;
        }
        if (key.keysym.sym == SDLK_F3) {
            open_tracks_folder();
            show_editor_status(editor, "OPENED TRACKS FOLDER");
            return;
        }
        if (control && key.keysym.sym == SDLK_c) {
            const auto code = game::make_share_code(editor.track);
            if (SDL_SetClipboardText(code.c_str()) != 0) {
                throw std::runtime_error(std::string("clipboard error: ") + SDL_GetError());
            }
            show_editor_status(editor, "SHARE CODE COPIED - PASTE ONLINE");
            return;
        }
        if (control && key.keysym.sym == SDLK_v) {
            char* clipboard = SDL_GetClipboardText();
            if (clipboard == nullptr) {
                throw std::runtime_error(std::string("clipboard error: ") + SDL_GetError());
            }
            try {
                editor.track = game::parse_share_code(clipboard);
            } catch (...) {
                SDL_free(clipboard);
                throw;
            }
            SDL_free(clipboard);
            editor.selected_section = 0;
            show_editor_status(editor, "SHARED TRACK IMPORTED");
            return;
        }
    } catch (const std::exception& error) {
        show_editor_status(editor, std::string("ERROR: ") + error.what());
        return;
    }

    try {
        switch (key.keysym.sym) {
        case SDLK_F1:
            editor.active = false;
            break;
        case SDLK_LEFT:
            editor.selected_section = std::max(0, editor.selected_section - 1);
            break;
        case SDLK_RIGHT:
            editor.selected_section = std::min(
                static_cast<int>(editor.track.sections.size()) - 1,
                editor.selected_section + 1);
            break;
        case SDLK_UP:
            adjust_elevation(editor, 1);
            break;
        case SDLK_DOWN:
            adjust_elevation(editor, -1);
            break;
        case SDLK_SPACE:
            cycle_obstacle(editor);
            break;
        case SDLK_LEFTBRACKET:
            game::remove_section(
                editor.track, static_cast<std::size_t>(editor.selected_section));
            editor.selected_section = std::min(
                editor.selected_section,
                static_cast<int>(editor.track.sections.size()) - 1);
            show_editor_status(editor, "SECTION REMOVED");
            break;
        case SDLK_RIGHTBRACKET:
            game::insert_section(
                editor.track, static_cast<std::size_t>(editor.selected_section + 1));
            ++editor.selected_section;
            show_editor_status(editor, "SECTION ADDED");
            break;
        case SDLK_n:
            begin_track_name_edit(editor);
            break;
        default:
            break;
        }
    } catch (const std::exception& error) {
        show_editor_status(editor, std::string("ERROR: ") + error.what());
    }
}

SDL_Color obstacle_color(game::Obstacle obstacle)
{
    switch (obstacle) {
    case game::Obstacle::Bump: return {163, 106, 52, 255};
    case game::Obstacle::Ramp: return {230, 160, 37, 255};
    case game::Obstacle::Water: return {37, 120, 194, 255};
    case game::Obstacle::None: return {79, 148, 67, 255};
    }
    return {79, 148, 67, 255};
}

void draw_track_editor(SDL_Renderer* renderer, const TrackEditor& editor)
{
    SDL_SetRenderDrawColor(renderer, 34, 55, 69, 255);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawColor(renderer, 151, 192, 212, 255);
    SDL_Rect track_background{0, 58, kEditorWidth, 142};
    SDL_RenderFillRect(renderer, &track_background);

    draw_text(renderer, 8, 8, "PC TRACK EDITOR", {250, 244, 224, 255});
    draw_text(renderer, 8, 20, "TRACK " + editor.track.name, {245, 245, 226, 255});
    draw_text(renderer, 8, 34, "ARROWS HEIGHT/SELECT SPACE OBSTACLE", {245, 245, 226, 255});
    draw_text(renderer, 8, 46, "CTRL S SAVE CTRL C SHARE CTRL V IMPORT", {245, 245, 226, 255});

    const auto cell_width =
        static_cast<double>(kEditorGridWidth) / editor.track.sections.size();
    constexpr int base_y = 150;
    for (std::size_t index = 0; index < editor.track.sections.size(); ++index) {
        const auto x = kEditorGridX + static_cast<int>(std::round(index * cell_width));
        const auto right = kEditorGridX
            + static_cast<int>(std::round((index + 1) * cell_width));
        const auto width = std::max(1, right - x - 1);
        const auto ground =
            base_y - editor.track.sections[index].elevation * 13;
        SDL_SetRenderDrawColor(
            renderer,
            obstacle_color(editor.track.sections[index].obstacle).r,
            obstacle_color(editor.track.sections[index].obstacle).g,
            obstacle_color(editor.track.sections[index].obstacle).b,
            255);
        SDL_Rect ground_fill{x, ground, width, kEditorHeight - ground};
        SDL_RenderFillRect(renderer, &ground_fill);
        SDL_SetRenderDrawColor(renderer, 42, 75, 43, 255);
        SDL_RenderDrawLine(renderer, x, ground, right - 1, ground);
        const auto obstacle = editor.track.sections[index].obstacle;
        if (obstacle == game::Obstacle::Ramp) {
            SDL_SetRenderDrawColor(renderer, 244, 192, 75, 255);
            SDL_RenderDrawLine(renderer, x + 1, ground, right - 1, ground - 12);
        } else if (obstacle == game::Obstacle::Bump) {
            SDL_SetRenderDrawColor(renderer, 115, 77, 42, 255);
            SDL_Rect bump{x + width / 4, ground - 6, std::max(1, width / 2), 6};
            SDL_RenderFillRect(renderer, &bump);
        } else if (obstacle == game::Obstacle::Water) {
            SDL_SetRenderDrawColor(renderer, 43, 123, 194, 255);
            SDL_Rect water{x + 1, ground - 2, std::max(1, width - 2), 4};
            SDL_RenderFillRect(renderer, &water);
        }
        if (static_cast<int>(index) == editor.selected_section) {
            SDL_SetRenderDrawColor(renderer, 255, 244, 156, 255);
            SDL_Rect selected{x, ground - 16, std::max(1, right - x - 1), kEditorHeight - ground + 16};
            SDL_RenderDrawRect(renderer, &selected);
        }
    }

    const auto& selected =
        editor.track.sections[static_cast<std::size_t>(editor.selected_section)];
    static constexpr const char* obstacle_names[] = {"NONE", "BUMP", "RAMP", "WATER"};
    draw_text(
        renderer,
        8,
        207,
        "SECTION " + std::to_string(editor.selected_section + 1) + "/"
            + std::to_string(editor.track.sections.size())
            + " H " + std::to_string(static_cast<int>(selected.elevation))
            + " " + obstacle_names[static_cast<unsigned>(selected.obstacle)],
        {32, 54, 64, 255});
    draw_text(renderer, 8, 219, "N RENAME [ ] SIZE F1 RETURN F3 FILES", {32, 54, 64, 255});
    draw_text(
        renderer,
        8,
        231,
        editor.status_frames > 0
            ? editor.status
            : "SHARE CODE IS TEXT - POST IT TO A CHAT OR FORUM",
        {239, 239, 222, 255});
}

void handle_editor_mouse(TrackEditor& editor, SDL_Renderer* renderer, int x, int y, Uint8 button)
{
    float logical_x = 0;
    float logical_y = 0;
    SDL_RenderWindowToLogical(renderer, x, y, &logical_x, &logical_y);
    if (logical_x < kEditorGridX || logical_x >= kEditorGridX + kEditorGridWidth) {
        return;
    }
    const auto cell_width =
        static_cast<double>(kEditorGridWidth) / editor.track.sections.size();
    const auto index = static_cast<int>((logical_x - kEditorGridX) / cell_width);
    if (index < 0 || index >= static_cast<int>(editor.track.sections.size())) {
        return;
    }
    editor.selected_section = index;
    if (button == SDL_BUTTON_RIGHT) {
        cycle_obstacle(editor);
    }
}

void handle_track_drop(TrackEditor& editor, const SDL_DropEvent& drop)
{
    if (drop.file == nullptr) {
        return;
    }
    try {
        load_track(editor, path_from_utf8(drop.file));
        editor.active = true;
    } catch (const std::exception& error) {
        show_editor_status(editor, std::string("ERROR: ") + error.what());
    }
    SDL_free(drop.file);
}

std::filesystem::path default_rom_path()
{
    char* base_path = SDL_GetBasePath();
    if (base_path == nullptr) {
        throw std::runtime_error(std::string("SDL could not locate the application folder: ") + SDL_GetError());
    }

    std::filesystem::path path = std::filesystem::path(base_path) / "_excitebike.nes";
    SDL_free(base_path);
    return path;
}

int run_rom_smoke_test(const std::filesystem::path& rom_path)
{
    NES::Emulator emulator(rom_path, false);
    for (int frame = 0; frame < 10; ++frame) {
        emulator.RunFrame();
    }

    const NES::Byte* pixels = emulator.GetScreenData();
    if (pixels == nullptr) {
        std::cerr << "NES emulator produced no frame buffer.\n";
        return 1;
    }

    std::set<std::uint32_t> colors;
    constexpr std::size_t pixel_count = NES::NES_WIDTH * NES::NES_HEIGHT;
    for (std::size_t pixel = 0; pixel < pixel_count; ++pixel) {
        const std::size_t offset = pixel * 4;
        const std::uint32_t color =
            (static_cast<std::uint32_t>(pixels[offset]) << 16) |
            (static_cast<std::uint32_t>(pixels[offset + 1]) << 8) |
            static_cast<std::uint32_t>(pixels[offset + 2]);
        colors.insert(color);
    }

    if (colors.size() < 4) {
        std::cerr << "Excitebike ROM booted, but rendered only " << colors.size()
                  << " distinct colors.\n";
        return 1;
    }

    std::cout << "Excitebike ROM booted and rendered " << colors.size()
              << " distinct colors.\n";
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
        const std::filesystem::path rom_path =
            explicit_rom ? std::filesystem::absolute(argv[2]) : default_rom_path();
        if (smoke_test) {
            return run_rom_smoke_test(rom_path);
        }

        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
            throw std::runtime_error(std::string("SDL initialization failed: ") + SDL_GetError());
        }
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

        auto emulator = std::make_unique<NES::Emulator>(rom_path);
        SDL_Window* window = SDL_CreateWindow(
            "Excitebike - F2 track editor - F11 fullscreen - Esc quit",
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            NES::NES_WIDTH * 3,
            NES::NES_HEIGHT * 3,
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

        SDL_RenderSetLogicalSize(renderer, NES::NES_WIDTH, NES::NES_HEIGHT);
        SDL_Texture* texture = SDL_CreateTexture(
            renderer,
            SDL_PIXELFORMAT_RGBA32,
            SDL_TEXTUREACCESS_STREAMING,
            NES::NES_WIDTH,
            NES::NES_HEIGHT);
        if (texture == nullptr) {
            const std::string error = SDL_GetError();
            SDL_DestroyRenderer(renderer);
            SDL_DestroyWindow(window);
            throw std::runtime_error("SDL texture creation failed: " + error);
        }

        SDL_GameController* controller = nullptr;
        for (int index = 0; index < SDL_NumJoysticks(); ++index) {
            if (SDL_IsGameController(index)) {
                controller = SDL_GameControllerOpen(index);
                if (controller != nullptr) {
                    break;
                }
            }
        }

        TrackEditor track_editor;
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) {
                    running = false;
                } else if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
                    if (event.key.keysym.sym == SDLK_ESCAPE) {
                        if (track_editor.active || track_editor.editing_name) {
                            if (track_editor.editing_name) {
                                end_track_name_edit(track_editor, true);
                            } else {
                                track_editor.active = false;
                            }
                        } else {
                            running = false;
                        }
                    } else if (event.key.keysym.sym == SDLK_F11) {
                        const Uint32 flags = SDL_GetWindowFlags(window);
                        SDL_SetWindowFullscreen(window,
                            (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0
                                ? 0
                                : SDL_WINDOW_FULLSCREEN_DESKTOP);
                    } else if (track_editor.active) {
                        handle_editor_key(track_editor, event.key);
                    } else if (event.key.keysym.sym == SDLK_F2) {
                        track_editor.active = true;
                        show_editor_status(track_editor, "TRACK EDITOR");
                    }
                } else if (event.type == SDL_TEXTINPUT && track_editor.active) {
                    handle_editor_text(track_editor, event.text);
                } else if (event.type == SDL_MOUSEBUTTONDOWN && track_editor.active) {
                    handle_editor_mouse(
                        track_editor, renderer, event.button.x, event.button.y, event.button.button);
                } else if (event.type == SDL_MOUSEWHEEL && track_editor.active) {
                    adjust_elevation(track_editor, event.wheel.y);
                } else if (event.type == SDL_DROPFILE) {
                    handle_track_drop(track_editor, event.drop);
                } else if (event.type == SDL_CONTROLLERDEVICEADDED && controller == nullptr) {
                    controller = SDL_GameControllerOpen(event.cdevice.which);
                } else if (event.type == SDL_CONTROLLERDEVICEREMOVED &&
                           controller != nullptr &&
                           SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == event.cdevice.which) {
                    SDL_GameControllerClose(controller);
                    controller = nullptr;
                }
            }

            if (track_editor.active) {
                emulator->SetController1State(0);
                draw_track_editor(renderer, track_editor);
                if (track_editor.status_frames > 0) {
                    --track_editor.status_frames;
                }
            } else {
                update_controller(*emulator, controller);
                emulator->Update();
                SDL_UpdateTexture(
                    texture,
                    nullptr,
                    emulator->GetScreenData(),
                    NES::NES_WIDTH * 4);
                SDL_RenderClear(renderer);
                SDL_RenderCopy(renderer, texture, nullptr, nullptr);
            }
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
