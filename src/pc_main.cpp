#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "game/race.h"
#include "game/track.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iostream>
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

constexpr int kWindowWidth = 800;
constexpr int kWindowHeight = 600;
constexpr int kBikeX = 164;
constexpr int kBaseGroundY = 438;
constexpr int kEditorGridX = 40;
constexpr int kEditorGridWidth = kWindowWidth - 80;

enum class Screen {
    Race,
    Editor,
};

struct App {
    game::Track track = game::make_default_track();
    game::RaceState race;
    Screen screen = Screen::Race;
    int selected_section = 0;
    bool editing_name = false;
    bool jump_requested = false;
    int status_frames = 0;
    std::string status = "UP ACCELERATE  DOWN BRAKE  SHIFT TURBO  SPACE JUMP";
    std::string previous_track_name;
};

using Glyph = std::array<std::uint8_t, 5>;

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

void set_color(SDL_Renderer* renderer, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

void fill_rect(SDL_Renderer* renderer, SDL_Rect rect, SDL_Color color)
{
    set_color(renderer, color);
    SDL_RenderFillRect(renderer, &rect);
}

void draw_text(SDL_Renderer* renderer, int x, int y, const std::string& text, SDL_Color color, int scale = 2)
{
    set_color(renderer, color);
    for (const char character : text) {
        const auto glyph = glyph_for(character);
        for (int row = 0; row < 5; ++row) {
            for (int column = 0; column < 3; ++column) {
                if ((glyph[row] & (1U << (2 - column))) != 0) {
                    SDL_Rect pixel{x + column * scale, y + row * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
        x += 4 * scale;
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
        directory = std::filesystem::u8path(preference_path) / "tracks";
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

void show_status(App& app, const std::string& message)
{
    app.status = message;
    app.status_frames = 300;
}

void save_current_track(App& app)
{
    const auto path = track_path(app.track);
    game::save_track_file(path, app.track);
    show_status(app, "SAVED " + path.filename().string() + " - PRESS F3");
}

void load_track(App& app, const std::filesystem::path& path)
{
    auto loaded = game::load_track_file(path);
    app.track = std::move(loaded);
    app.selected_section = std::clamp(
        app.selected_section,
        0,
        static_cast<int>(app.track.sections.size()) - 1);
    game::reset_race(app.race);
    show_status(app, "LOADED " + path.filename().string());
}

void copy_share_code(App& app)
{
    const auto code = game::make_share_code(app.track);
    if (SDL_SetClipboardText(code.c_str()) != 0) {
        throw std::runtime_error(std::string("clipboard error: ") + SDL_GetError());
    }
    show_status(app, "SHARE CODE COPIED - PASTE IT ONLINE");
}

void paste_share_code(App& app)
{
    char* clipboard = SDL_GetClipboardText();
    if (clipboard == nullptr) {
        throw std::runtime_error(std::string("clipboard error: ") + SDL_GetError());
    }
    try {
        auto loaded = game::parse_share_code(clipboard);
        app.track = std::move(loaded);
        app.selected_section = 0;
        game::reset_race(app.race);
        show_status(app, "SHARED TRACK IMPORTED");
    } catch (...) {
        SDL_free(clipboard);
        throw;
    }
    SDL_free(clipboard);
}

void adjust_elevation(App& app, int change)
{
    auto& elevation = app.track.sections[static_cast<std::size_t>(app.selected_section)].elevation;
    elevation = static_cast<std::int8_t>(std::clamp(static_cast<int>(elevation) + change, -2, 2));
}

void cycle_obstacle(App& app)
{
    auto& obstacle = app.track.sections[static_cast<std::size_t>(app.selected_section)].obstacle;
    const auto next = (static_cast<unsigned>(obstacle) + 1U) % 4U;
    obstacle = static_cast<game::Obstacle>(next);
}

void begin_track_name_edit(App& app)
{
    app.previous_track_name = app.track.name;
    app.track.name.clear();
    app.editing_name = true;
    SDL_StartTextInput();
    show_status(app, "TYPE TRACK NAME - ENTER TO FINISH");
}

void end_track_name_edit(App& app)
{
    if (app.track.name.empty()) {
        app.track.name = app.previous_track_name.empty()
            ? "CUSTOM TRACK"
            : app.previous_track_name;
    }
    app.previous_track_name.clear();
    app.editing_name = false;
    SDL_StopTextInput();
    show_status(app, "TRACK NAME UPDATED");
}

void handle_key(App& app, const SDL_KeyboardEvent& key)
{
    if (key.repeat != 0) {
        return;
    }

    if (app.editing_name) {
        if (key.keysym.sym == SDLK_BACKSPACE && !app.track.name.empty()) {
            app.track.name.pop_back();
        } else if (key.keysym.sym == SDLK_RETURN || key.keysym.sym == SDLK_KP_ENTER) {
            end_track_name_edit(app);
        } else if (key.keysym.sym == SDLK_ESCAPE) {
            end_track_name_edit(app);
        }
        return;
    }

    const bool control = (key.keysym.mod & KMOD_CTRL) != 0;
    try {
        if (control && key.keysym.sym == SDLK_s) {
            save_current_track(app);
            return;
        }
        if (control && key.keysym.sym == SDLK_o) {
            const auto path = track_path(app.track);
            if (std::filesystem::exists(path)) {
                load_track(app, path);
            } else {
                show_status(app, "DROP AN EBTRACK FILE TO LOAD");
            }
            return;
        }
        if (key.keysym.sym == SDLK_F3) {
            open_tracks_folder();
            show_status(app, "OPENED USER TRACKS FOLDER");
            return;
        }
        if (control && key.keysym.sym == SDLK_c) {
            copy_share_code(app);
            return;
        }
        if (control && key.keysym.sym == SDLK_v) {
            paste_share_code(app);
            return;
        }
    } catch (const std::exception& error) {
        show_status(app, std::string("ERROR: ") + error.what());
        return;
    }

    if (key.keysym.sym == SDLK_F1) {
        app.screen = Screen::Race;
        game::reset_race(app.race);
        show_status(app, "RACE MODE");
        return;
    }
    if (key.keysym.sym == SDLK_F2) {
        app.screen = Screen::Editor;
        show_status(app, "TRACK EDITOR");
        return;
    }

    if (app.screen == Screen::Editor) {
        switch (key.keysym.sym) {
        case SDLK_LEFT:
            app.selected_section = std::max(0, app.selected_section - 1);
            break;
        case SDLK_RIGHT:
            app.selected_section = std::min(
                static_cast<int>(app.track.sections.size()) - 1,
                app.selected_section + 1);
            break;
        case SDLK_UP:
            adjust_elevation(app, 1);
            break;
        case SDLK_DOWN:
            adjust_elevation(app, -1);
            break;
        case SDLK_SPACE:
            cycle_obstacle(app);
            break;
        case SDLK_LEFTBRACKET:
            game::remove_section(app.track, static_cast<std::size_t>(app.selected_section));
            app.selected_section = std::min(
                app.selected_section,
                static_cast<int>(app.track.sections.size()) - 1);
            show_status(app, "SECTION REMOVED");
            break;
        case SDLK_RIGHTBRACKET:
            game::insert_section(app.track, static_cast<std::size_t>(app.selected_section + 1));
            ++app.selected_section;
            show_status(app, "SECTION ADDED");
            break;
        case SDLK_n:
            begin_track_name_edit(app);
            break;
        default:
            break;
        }
    } else {
        if (key.keysym.sym == SDLK_r) {
            game::reset_race(app.race);
            show_status(app, "RACE RESTARTED");
        } else if (key.keysym.sym == SDLK_SPACE) {
            app.jump_requested = true;
        }
    }
}

void handle_text_input(App& app, const SDL_TextInputEvent& input)
{
    if (!app.editing_name || app.track.name.size() >= 32) {
        return;
    }
    for (const unsigned char character : std::string(input.text)) {
        if (app.track.name.size() >= 32) {
            break;
        }
        if (std::isalnum(character) || character == ' ' || character == '-' || character == '_') {
            app.track.name.push_back(static_cast<char>(character));
        }
    }
}

void handle_mouse(App& app, const SDL_MouseButtonEvent& mouse)
{
    if (app.screen != Screen::Editor || mouse.x < kEditorGridX
        || mouse.x >= kEditorGridX + kEditorGridWidth) {
        return;
    }
    const auto cell_width = static_cast<double>(kEditorGridWidth) / app.track.sections.size();
    const auto index = static_cast<int>((mouse.x - kEditorGridX) / cell_width);
    if (index < 0 || index >= static_cast<int>(app.track.sections.size())) {
        return;
    }
    app.selected_section = index;
    if (mouse.button == SDL_BUTTON_RIGHT) {
        cycle_obstacle(app);
    }
}

int ground_for_section(const game::Track& track, int section)
{
    if (section < 0 || section >= static_cast<int>(track.sections.size())) {
        return kBaseGroundY;
    }
    return kBaseGroundY - track.sections[static_cast<std::size_t>(section)].elevation * 24;
}

void draw_wheel(SDL_Renderer* renderer, int center_x, int center_y)
{
    static constexpr int widths[] = {5, 9, 11, 11, 9, 5};
    set_color(renderer, SDL_Color{18, 22, 27, 255});
    for (int row = 0; row < 6; ++row) {
        SDL_RenderDrawLine(
            renderer,
            center_x - widths[row] / 2,
            center_y + row - 3,
            center_x + widths[row] / 2,
            center_y + row - 3);
    }
    set_color(renderer, SDL_Color{194, 202, 205, 255});
    SDL_RenderDrawPoint(renderer, center_x, center_y);
}

void draw_bike(SDL_Renderer* renderer, int x, int ground_y, int jump_frames, bool crashed)
{
    const auto progress = 1.0 - static_cast<double>(jump_frames) / 22.0;
    const auto jump_height = jump_frames > 0
        ? static_cast<int>(std::sin(progress * 3.14159265358979323846) * 55.0)
        : 0;
    const auto center_y = ground_y - 10 - jump_height;
    const auto back_wheel_x = x - 20;
    const auto front_wheel_x = x + 24;
    const auto wheel_y = center_y + 7;

    draw_wheel(renderer, back_wheel_x, wheel_y);
    draw_wheel(renderer, front_wheel_x, wheel_y);
    set_color(renderer, crashed
        ? SDL_Color{238, 186, 58, 255}
        : SDL_Color{238, 66, 54, 255});
    SDL_RenderDrawLine(renderer, back_wheel_x, wheel_y, x - 2, center_y - 4);
    SDL_RenderDrawLine(renderer, x - 2, center_y - 4, front_wheel_x, wheel_y);
    SDL_RenderDrawLine(renderer, back_wheel_x, wheel_y, x + 6, wheel_y);
    SDL_RenderDrawLine(renderer, x + 6, wheel_y, x - 2, center_y - 4);
    SDL_RenderDrawLine(renderer, x - 4, center_y - 7, x + 7, center_y - 7);
    SDL_RenderDrawLine(renderer, x + 18, center_y - 5, x + 29, center_y - 5);
    SDL_Rect engine{x - 2, center_y - 2, 13, 9};
    SDL_RenderFillRect(renderer, &engine);
    set_color(renderer, SDL_Color{238, 211, 170, 255});
    SDL_RenderDrawLine(renderer, x + 3, center_y - 12, x + 11, center_y - 7);
    SDL_RenderDrawLine(renderer, x + 11, center_y - 7, x + 17, center_y - 1);
    SDL_RenderDrawLine(renderer, x + 3, center_y - 12, x - 3, center_y - 2);
}

void draw_race(SDL_Renderer* renderer, const App& app)
{
    const auto sky = SDL_Color{105, 176, 224, 255};
    fill_rect(renderer, SDL_Rect{0, 0, kWindowWidth, kWindowHeight}, sky);
    fill_rect(renderer, SDL_Rect{0, 350, kWindowWidth, 120}, SDL_Color{184, 213, 227, 255});

    int previous_ground = kBaseGroundY;
    for (int x = 0; x < kWindowWidth; x += 3) {
        const auto world_x = std::max(0.0, app.race.distance + x - kBikeX);
        const auto section = static_cast<int>(world_x / game::kSectionWidth);
        const auto ground = ground_for_section(app.track, section);
        set_color(renderer, SDL_Color{71, 133, 63, 255});
        SDL_RenderDrawLine(renderer, x, ground, x, kWindowHeight);
        set_color(renderer, SDL_Color{53, 89, 46, 255});
        SDL_RenderDrawLine(renderer, x, ground, x + 3, previous_ground);
        previous_ground = ground;
    }

    for (std::size_t index = 0; index < app.track.sections.size(); ++index) {
        const auto world_x = static_cast<double>(index) * game::kSectionWidth
            + game::kSectionWidth / 2.0;
        const auto screen_x = static_cast<int>(kBikeX + world_x - app.race.distance);
        if (screen_x < -30 || screen_x > kWindowWidth + 30) {
            continue;
        }
        const auto ground = ground_for_section(app.track, static_cast<int>(index));
        const auto obstacle = app.track.sections[index].obstacle;
        if (obstacle == game::Obstacle::Bump) {
            fill_rect(renderer, SDL_Rect{screen_x - 12, ground - 12, 24, 12},
                SDL_Color{126, 91, 56, 255});
        } else if (obstacle == game::Obstacle::Ramp) {
            set_color(renderer, SDL_Color{241, 172, 44, 255});
            SDL_RenderDrawLine(renderer, screen_x - 17, ground, screen_x + 14, ground - 25);
            SDL_RenderDrawLine(renderer, screen_x + 14, ground - 25, screen_x + 22, ground - 25);
        } else if (obstacle == game::Obstacle::Water) {
            fill_rect(renderer, SDL_Rect{screen_x - 16, ground - 3, 32, 9},
                SDL_Color{43, 123, 194, 255});
        }
    }

    const auto finish_x = static_cast<int>(
        kBikeX + app.track.sections.size() * game::kSectionWidth - app.race.distance);
    if (finish_x >= 0 && finish_x < kWindowWidth) {
        set_color(renderer, SDL_Color{250, 245, 220, 255});
        SDL_RenderDrawLine(renderer, finish_x, 260, finish_x, kBaseGroundY);
        draw_text(renderer, finish_x - 20, 244, "FINISH", SDL_Color{255, 255, 255, 255}, 1);
    }

    const auto player_section = static_cast<int>(app.race.distance / game::kSectionWidth);
    const auto ground = ground_for_section(app.track, player_section);
    draw_bike(renderer, kBikeX, ground, app.race.jump_frames, app.race.crash_frames > 0);

    draw_text(renderer, 24, 22, "EXCITEBIKE PC", SDL_Color{19, 40, 60, 255}, 3);
    draw_text(renderer, 24, 60, "F1 RACE  F2 EDIT  R RESTART", SDL_Color{19, 40, 60, 255}, 2);
    draw_text(renderer, 24, 86, "UP ACCEL  DOWN BRAKE  SHIFT TURBO  SPACE JUMP",
        SDL_Color{19, 40, 60, 255}, 2);

    const auto speed = static_cast<int>(app.race.speed * 10);
    draw_text(renderer, 24, 120, "SPEED " + std::to_string(speed)
        + "  HEAT " + std::to_string(app.race.heat), SDL_Color{25, 45, 59, 255}, 2);
    if (app.race.overheated) {
        draw_text(renderer, 24, 144, "ENGINE OVERHEATED - COOL DOWN",
            SDL_Color{176, 38, 35, 255}, 2);
    }
    if (app.race.crash_frames > 0) {
        draw_text(renderer, 290, 300, "CRASH", SDL_Color{255, 239, 201, 255}, 4);
    } else if (app.race.finished) {
        draw_text(renderer, 270, 300, "FINISH - PRESS R", SDL_Color{255, 255, 255, 255}, 3);
    }

    fill_rect(renderer, SDL_Rect{0, kWindowHeight - 34, kWindowWidth, 34},
        SDL_Color{23, 33, 40, 255});
    draw_text(renderer, 14, kWindowHeight - 26,
        app.status_frames > 0 ? app.status : "F2 EDIT TRACK   CTRL S SAVE   CTRL C SHARE",
        SDL_Color{239, 239, 222, 255}, 2);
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

void draw_editor(SDL_Renderer* renderer, const App& app)
{
    fill_rect(renderer, SDL_Rect{0, 0, kWindowWidth, kWindowHeight},
        SDL_Color{49, 80, 105, 255});
    fill_rect(renderer, SDL_Rect{0, 190, kWindowWidth, 370},
        SDL_Color{151, 192, 212, 255});

    draw_text(renderer, 24, 20, "TRACK EDITOR", SDL_Color{250, 244, 224, 255}, 3);
    draw_text(renderer, 24, 58, "TRACK " + app.track.name, SDL_Color{245, 245, 226, 255}, 2);
    draw_text(renderer, 24, 88, "ARROWS SELECT AND CHANGE HEIGHT  SPACE CYCLE OBSTACLE",
        SDL_Color{245, 245, 226, 255}, 2);
    draw_text(renderer, 24, 114, "MOUSE CLICK SELECT  RIGHT CLICK OBSTACLE  WHEEL HEIGHT",
        SDL_Color{245, 245, 226, 255}, 2);
    draw_text(renderer, 24, 140, "CTRL S SAVE  CTRL O LOAD  CTRL C SHARE  CTRL V IMPORT",
        SDL_Color{245, 245, 226, 255}, 2);
    draw_text(renderer, 24, 166, "N RENAME  [ ] REMOVE/ADD  F1 RACE  F3 FILES",
        SDL_Color{245, 245, 226, 255}, 2);

    const auto cell_width = static_cast<double>(kEditorGridWidth) / app.track.sections.size();
    const int base_y = 430;
    for (std::size_t index = 0; index < app.track.sections.size(); ++index) {
        const auto x = kEditorGridX + static_cast<int>(std::round(index * cell_width));
        const auto right = kEditorGridX + static_cast<int>(std::round((index + 1) * cell_width));
        const auto width = std::max(1, right - x - 1);
        const auto ground = base_y - app.track.sections[index].elevation * 24;
        fill_rect(renderer, SDL_Rect{x, ground, width, kWindowHeight - ground},
            obstacle_color(app.track.sections[index].obstacle));
        set_color(renderer, SDL_Color{42, 75, 43, 255});
        SDL_RenderDrawLine(renderer, x, ground, right - 1, ground);
        if (app.track.sections[index].obstacle == game::Obstacle::Ramp) {
            set_color(renderer, SDL_Color{244, 192, 75, 255});
            SDL_RenderDrawLine(renderer, x + 1, ground, right - 1, ground - 19);
        } else if (app.track.sections[index].obstacle == game::Obstacle::Bump) {
            fill_rect(renderer, SDL_Rect{x + width / 4, ground - 10, std::max(2, width / 2), 10},
                SDL_Color{115, 77, 42, 255});
        } else if (app.track.sections[index].obstacle == game::Obstacle::Water) {
            fill_rect(renderer, SDL_Rect{x + 1, ground - 3, width - 2, 6},
                SDL_Color{43, 123, 194, 255});
        }
        if (static_cast<int>(index) == app.selected_section) {
            set_color(renderer, SDL_Color{255, 244, 156, 255});
            SDL_Rect selected{x, ground - 28, width, kWindowHeight - ground + 28};
            SDL_RenderDrawRect(renderer, &selected);
        }
    }

    const auto& selected = app.track.sections[static_cast<std::size_t>(app.selected_section)];
    const char* obstacle_names[] = {"NONE", "BUMP", "RAMP", "WATER"};
    draw_text(renderer, 24, 474,
        "SECTION " + std::to_string(app.selected_section + 1) + "/"
            + std::to_string(app.track.sections.size())
            + "  HEIGHT " + std::to_string(static_cast<int>(selected.elevation))
            + "  OBSTACLE " + obstacle_names[static_cast<unsigned>(selected.obstacle)],
        SDL_Color{29, 49, 58, 255}, 2);
    draw_text(renderer, 24, 534,
        "DROP EBTRACK TO LOAD A FILE - SHARE CODE WORKS IN ANY CHAT",
        SDL_Color{29, 49, 58, 255}, 2);
    draw_text(renderer, 24, 510,
        "RACE THE TRACK WITH F1 - FILES ARE SAVED IN THE TRACKS FOLDER",
        SDL_Color{29, 49, 58, 255}, 2);

    fill_rect(renderer, SDL_Rect{0, kWindowHeight - 34, kWindowWidth, 34},
        SDL_Color{23, 33, 40, 255});
    draw_text(renderer, 14, kWindowHeight - 26,
        app.status_frames > 0 ? app.status : "SHARE CODE IS PLAIN TEXT - PASTE IT INTO A CHAT OR FORUM",
        SDL_Color{239, 239, 222, 255}, 2);
}

void handle_drop(App& app, const SDL_DropEvent& drop)
{
    if (drop.file == nullptr) {
        return;
    }
    try {
        load_track(app, std::filesystem::u8path(drop.file));
    } catch (const std::exception& error) {
        show_status(app, std::string("ERROR: ") + error.what());
    }
    SDL_free(drop.file);
}

} // namespace

int main(int argc, char** argv)
{
    const bool smoke_test = argc == 2 && std::string(argv[1]) == "--smoke-test";
    if (argc > 1 && !smoke_test) {
        std::cerr << "usage: excitebike_pc [--smoke-test]\n";
        return 2;
    }

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        std::cerr << "SDL initialization failed: " << SDL_GetError() << '\n';
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "Excitebike PC - Race and Track Editor",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        kWindowWidth,
        kWindowHeight,
        SDL_WINDOW_SHOWN);
    if (window == nullptr) {
        std::cerr << "SDL window creation failed: " << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (renderer == nullptr) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer == nullptr) {
        std::cerr << "SDL renderer creation failed: " << SDL_GetError() << '\n';
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    App app;
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    if (smoke_test) {
        draw_race(renderer, app);
        SDL_RenderPresent(renderer);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    }

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_KEYDOWN) {
                handle_key(app, event.key);
            } else if (event.type == SDL_TEXTINPUT) {
                handle_text_input(app, event.text);
            } else if (event.type == SDL_MOUSEBUTTONDOWN) {
                handle_mouse(app, event.button);
            } else if (event.type == SDL_MOUSEWHEEL && app.screen == Screen::Editor) {
                adjust_elevation(app, event.wheel.y);
            } else if (event.type == SDL_DROPFILE) {
                handle_drop(app, event.drop);
            }
        }

        if (app.screen == Screen::Race) {
            const auto* keyboard = SDL_GetKeyboardState(nullptr);
            const game::RaceControls controls{
                keyboard[SDL_SCANCODE_UP] != 0 || keyboard[SDL_SCANCODE_W] != 0,
                keyboard[SDL_SCANCODE_DOWN] != 0 || keyboard[SDL_SCANCODE_S] != 0,
                keyboard[SDL_SCANCODE_LSHIFT] != 0 || keyboard[SDL_SCANCODE_RSHIFT] != 0,
                app.jump_requested,
            };
            game::advance_race(app.race, app.track, controls);
            app.jump_requested = false;
            draw_race(renderer, app);
        } else {
            draw_editor(renderer, app);
        }

        if (app.status_frames > 0) {
            --app.status_frames;
        }
        SDL_RenderPresent(renderer);
        SDL_Delay(16);
    }

    if (app.editing_name) {
        SDL_StopTextInput();
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
