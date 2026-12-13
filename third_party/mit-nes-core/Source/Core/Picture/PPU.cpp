///////////////////////////////////////////////////////////////////////////////
// Dependencies
///////////////////////////////////////////////////////////////////////////////
#include "Core/Picture/PPU.hpp"
#include "Core/Colors.hpp"
#include <algorithm>
#include <cstring>
#include <string>

///////////////////////////////////////////////////////////////////////////////
// Namespace NES
///////////////////////////////////////////////////////////////////////////////
namespace NES
{

namespace
{

void draw_pixel(
    std::vector<Byte>& screen,
    int x,
    int y,
    int screenWidth,
    Uint32 color)
{
    if (x < 0 || x >= screenWidth || y < 0 || y >= NES_HEIGHT)
    {
        return;
    }

    const int index = (y * NES_RENDER_WIDTH + x) * 4;
    screen[index + 0] = (color >> 24) & 0xFF;
    screen[index + 1] = (color >> 16) & 0xFF;
    screen[index + 2] = (color >> 8) & 0xFF;
    screen[index + 3] = 0xFF;
}

void fill_rect(
    std::vector<Byte>& screen,
    int x,
    int y,
    int width,
    int height,
    int screenWidth,
    Uint32 color)
{
    for (int row = y; row < y + height; ++row)
    {
        for (int column = x; column < x + width; ++column)
        {
            draw_pixel(screen, column, row, screenWidth, color);
        }
    }
}

int font_tile(char character)
{
    if (character >= '0' && character <= '9')
    {
        return 0x100 + character - '0';
    }
    if (character >= 'A' && character <= 'Z')
    {
        return 0x10A + character - 'A';
    }
    return -1;
}

void draw_game_text(
    PictureBus& bus,
    std::vector<Byte>& screen,
    int screenWidth,
    int x,
    int y,
    const std::string& text,
    Uint32 color)
{
    for (const char character : text)
    {
        const int tile = font_tile(character);
        if (tile >= 0)
        {
            const Address patternAddress = static_cast<Address>(tile * 16);
            for (int row = 0; row < 8; ++row)
            {
                const Byte lowPlane = bus.Read(patternAddress + row);
                const Byte highPlane = bus.Read(patternAddress + row + 8);
                for (int column = 0; column < 8; ++column)
                {
                    const int bit = 7 - column;
                    if (((lowPlane >> bit) & 1) != 0 ||
                        ((highPlane >> bit) & 1) != 0)
                    {
                        draw_pixel(screen, x + column, y + row, screenWidth, color);
                    }
                }
            }
        }
        x += 8;
    }
}

}

///////////////////////////////////////////////////////////////////////////////
PPU::PPU(PictureBus& bus)
    : m_bus(bus)
    , m_screen(NES_RENDER_WIDTH * VISIBLE_SCANLINES * 4, 0xFF)
    , m_displayScreen(NES_RENDER_WIDTH * VISIBLE_SCANLINES * 4, 0xFF)
    , m_buffer(NES_RENDER_WIDTH * VISIBLE_SCANLINES * 4, 0xFF)
    , m_spriteMemory(256, 0x00)
    , m_spriteZeroOnScanline(false)
    , m_widescreen(false)
    , m_pauseMenuSelection(-1)
    , m_restoreWidescreen(false)
    , m_pendingWidescreen(false)
    , m_widescreenChangePending(false)
    , m_backgroundCacheValid(false)
{
    for (int x = 0; x < NES_RENDER_WIDTH; x++)
    {
        for (int y = 0; y < VISIBLE_SCANLINES; y++)
        {
            m_screen[(y * NES_RENDER_WIDTH + x) * 4 + 0] = 0xFF; // R
            m_buffer[(y * NES_RENDER_WIDTH + x) * 4 + 0] = 0xFF; // R
            m_screen[(y * NES_RENDER_WIDTH + x) * 4 + 1] = 0x00; // G
            m_buffer[(y * NES_RENDER_WIDTH + x) * 4 + 1] = 0x00; // G
            m_screen[(y * NES_RENDER_WIDTH + x) * 4 + 2] = 0xFF; // B
            m_buffer[(y * NES_RENDER_WIDTH + x) * 4 + 2] = 0xFF; // B
            m_screen[(y * NES_RENDER_WIDTH + x) * 4 + 3] = 0xFF; // A
            m_buffer[(y * NES_RENDER_WIDTH + x) * 4 + 3] = 0xFF; // A
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
const std::vector<Byte>& PPU::GetScreen(void) const
{
    if (m_pauseMenuSelection >= 0)
    {
        m_displayScreen = m_screen;
        DrawPauseMenu(m_displayScreen);
        return m_displayScreen;
    }
    return (m_screen);
}

void PPU::SetPauseMenuSelection(int selection)
{
    m_pauseMenuSelection = selection >= 0 && selection < 3 ? selection : -1;
}

void PPU::DrawPauseMenu(std::vector<Byte>& screen) const
{
    const int screenWidth = m_widescreen ? NES_RENDER_WIDTH : SCANLINE_VISIBLE_DOTS;
    const int panelWidth = 188;
    const int panelHeight = 86;
    const int panelX = (screenWidth - panelWidth) / 2;
    const int panelY = 76;

    for (int y = 0; y < NES_HEIGHT; ++y)
    {
        for (int x = 0; x < screenWidth; ++x)
        {
            const int index = (y * NES_RENDER_WIDTH + x) * 4;
            screen[index + 0] = (screen[index + 0] * 2) / 3;
            screen[index + 1] = (screen[index + 1] * 2) / 3;
            screen[index + 2] = (screen[index + 2] * 2) / 3;
        }
    }

    fill_rect(
        screen, panelX, panelY, panelWidth, panelHeight, screenWidth, NES_COLORS[0x0C]);
    fill_rect(
        screen, panelX + 2, panelY + 2, panelWidth - 4, panelHeight - 4,
        screenWidth, NES_COLORS[0x01]);
    fill_rect(
        screen, panelX + 4, panelY + 4, panelWidth - 8, panelHeight - 8,
        screenWidth, NES_COLORS[0x0C]);
    fill_rect(
        screen, panelX + 5, panelY + 5, panelWidth - 10, 12,
        screenWidth, NES_COLORS[0x12]);

    draw_game_text(
        m_bus, screen, screenWidth, panelX + (panelWidth - 5 * 8) / 2,
        panelY + 7, "PAUSE", NES_COLORS[0x30]);

    constexpr int rowY[] = {103, 119, 135};
    constexpr const char* labels[] = {"CONTINUE", "RESTART RACE", "MAIN MENU"};
    for (int row = 0; row < 3; ++row)
    {
        if (row == m_pauseMenuSelection)
        {
            fill_rect(
                screen, panelX + 7, rowY[row] - 3, panelWidth - 14, 14,
                screenWidth, NES_COLORS[0x16]);
            fill_rect(
                screen, panelX + 11, rowY[row] - 2, 1, 10,
                screenWidth, NES_COLORS[0x30]);
            fill_rect(
                screen, panelX + 12, rowY[row] - 2, 6, 4,
                screenWidth, NES_COLORS[0x30]);
            fill_rect(
                screen, panelX + 12, rowY[row] - 2, 4, 2,
                screenWidth, NES_COLORS[0x26]);
        }
        draw_game_text(
            m_bus, screen, screenWidth, panelX + 25, rowY[row],
            labels[row], NES_COLORS[0x30]);
    }
}

void PPU::SetWidescreen(bool enabled)
{
    m_restoreWidescreen = false;
    m_pendingWidescreen = enabled;
    m_widescreenChangePending = m_widescreen != enabled;
}

void PPU::InvalidateBackgroundCache(void)
{
    m_backgroundCacheValid = false;
}

bool PPU::BackgroundPixelOpaque(Address address, int fineX)
{
    int tileAddress = 0x2000 | (address & 0x0FFF);
    const Byte tile = m_bus.Read(tileAddress);
    tileAddress = (tile * 16) + ((address >> 12) & 0x7);
    tileAddress |= static_cast<int>(m_bgPage) << 12;

    Byte color = (m_bus.Read(tileAddress) >> (7 ^ fineX)) & 1;
    color |= ((m_bus.Read(tileAddress + 8) >> (7 ^ fineX)) & 1) << 1;
    return color != 0;
}

bool PPU::SpritePixelOpaque(Byte index, int x, int y)
{
    const int spriteX = m_spriteMemory[index * 4 + 3];
    if (x < spriteX || x - spriteX >= 8)
    {
        return false;
    }

    const int spriteY = m_spriteMemory[index * 4 + 0] + 1;
    const Byte tile = m_spriteMemory[index * 4 + 1];
    const Byte attribute = m_spriteMemory[index * 4 + 2];
    const int length = m_longSprites ? 16 : 8;
    int xShift = (x - spriteX) % 8;
    int yOffset = (y - spriteY) % length;

    if ((attribute & 0x40) == 0)
    {
        xShift ^= 7;
    }
    if ((attribute & 0x80) != 0)
    {
        yOffset ^= (length - 1);
    }

    Address address = 0;
    if (!m_longSprites)
    {
        address = tile * 16 + yOffset;
        if (m_sprPage == CharacterPage::HIGH)
        {
            address += 0x1000;
        }
    }
    else
    {
        yOffset = (yOffset & 7) | ((yOffset & 8) << 1);
        address = (tile >> 1) * 32 + yOffset;
        address |= (tile & 1) << 12;
    }

    Byte color = (m_bus.Read(address) >> xShift) & 1;
    color |= ((m_bus.Read(address + 8) >> xShift) & 1) << 1;
    return color != 0;
}

///////////////////////////////////////////////////////////////////////////////
void PPU::Step(void)
{
    // Switch based on the current pipeline state
    switch (m_pipelineState)
    {
    case State::PRE_RENDER:
        PreRenderStep();
        break;
    case State::RENDER:
        RenderStep();
        break;
    case State::POST_RENDER:
        PostRenderStep();
        break;
    case State::VERTICAL_BLANK:
        VerticalBlankStep();
        break;
    }

    // Increment cycle and scanline
    m_cycle++;
}

///////////////////////////////////////////////////////////////////////////////
void PPU::Reset(void)
{
    // Let the ROM pass its first reset-time VBlank before restoring expanded output.
    m_restoreWidescreen =
        (m_widescreenChangePending ? m_pendingWidescreen : m_widescreen)
        || m_restoreWidescreen;
    m_widescreen = false;
    m_pendingWidescreen = false;
    m_widescreenChangePending = false;
    m_longSprites = false;
    m_generateInterrupt = false;
    m_greyscaleMode = false;
    m_vblank = false;
    m_sprZeroHit = false;
    m_spriteZeroOnScanline = false;
    m_spriteOverflow = false;
    m_showBackground = true;
    m_showSprites = true;
    m_evenFrame = true;
    m_firstWrite = true;
    m_hideEdgeSprites = false;
    m_hideEdgeBackground = false;
    m_dataAddress = 0x00;
    m_wideDataAddress = 0x00;
    m_cycle = 0;
    m_scanline = 0;
    m_spriteDataAddress = 0x00;
    m_dataBuffer = 0x00;
    m_fineXScroll = 0;
    m_wideFineXScroll = 0;
    m_tempAddress = 0x00;
    m_dataAddrIncrement = 1;
    InvalidateBackgroundCache();
    m_pipelineState = State::PRE_RENDER;
    std::fill(m_spriteMemory.begin(), m_spriteMemory.end(), 0xFF);
    m_scanlineSprites.reserve(8);
    m_scanlineSprites.resize(0);
}

///////////////////////////////////////////////////////////////////////////////
void PPU::PreRenderStep(void)
{
    bool showActors = m_showBackground && m_showSprites;

    if (m_cycle == 1)
    {
        if (m_widescreenChangePending)
        {
            m_widescreen = m_pendingWidescreen;
            m_widescreenChangePending = false;
            InvalidateBackgroundCache();
        }
        m_vblank = false;
        m_sprZeroHit = false;
    }
    else if (m_cycle == SCANLINE_VISIBLE_DOTS + 2 && showActors)
    {
        // Set bits related to horizontal position
        m_dataAddress &= ~0x41F;
        m_dataAddress |= m_tempAddress & 0x41F;
    }
    else if (m_cycle > 280 && m_cycle <= 304 && showActors)
    {
        // Set bits related to vertical position
        m_dataAddress &= ~0x7BE0;
        m_dataAddress |= m_tempAddress & 0x7BE0;
    }

    // If we are at the end of the pre-render scanline
    if (m_cycle >= SCANLINE_END_CYCLE - (!m_evenFrame && showActors))
    {
        m_pipelineState = State::RENDER;
        m_cycle = 0;
        m_scanline = 0;
    }

    // Handle IRQ for MMC3 mapper
    if (m_cycle == 260 && showActors)
    {
        m_bus.ScanlineIRQ();
    }
}

///////////////////////////////////////////////////////////////////////////////
void PPU::RenderStep(void)
{
    const int wideOffset = (NES_RENDER_WIDTH - SCANLINE_VISIBLE_DOTS) / 2;
    const int hardwareX = m_cycle - 1;
    const int x = hardwareX;
    const int logicalX = m_widescreen ? x - wideOffset : hardwareX;
    const bool outputPixel = m_widescreen
        ? m_cycle <= WIDESCREEN_VISIBLE_DOTS
        : m_cycle > 0 && m_cycle <= SCANLINE_VISIBLE_DOTS;

    if (m_widescreen && m_cycle == 1)
    {
        const int scrollX =
            ((m_dataAddress & 0x0400) != 0 ? 256 : 0) +
            (m_dataAddress & 0x001F) * 8 + m_fineXScroll;
        const int expandedScrollX =
            (scrollX - wideOffset + 512) % 512;
        m_wideFineXScroll = static_cast<Byte>(expandedScrollX % 8);
        const int coarseX = (expandedScrollX / 8) % 32;
        const int nameTableX = expandedScrollX / 256;
        m_wideDataAddress = static_cast<Address>(
            (m_dataAddress & ~0x041F) | (nameTableX << 10) | coarseX);
    }

    if (outputPixel)
    {
        Byte bgColor = 0;
        Byte sprColor = 0;
        bool bgOpaque = false;
        bool sprOpaque = true;
        bool spriteForeground = false;

        int y = m_scanline;
        Address& renderAddress = m_widescreen ? m_wideDataAddress : m_dataAddress;
        const Address logicalAddress = m_dataAddress;
        const int renderFineX =
            ((m_widescreen ? m_wideFineXScroll : m_fineXScroll) + x) % 8;

        if (m_showBackground)
        {
            if (!m_hideEdgeBackground || x >= 8)
            {
                if (!m_backgroundCacheValid
                    || m_cachedBackgroundAddress != renderAddress
                    || m_cachedBackgroundPage != m_bgPage)
                {
                    const int nameAddress = 0x2000 | (renderAddress & 0x0FFF);
                    const Byte tile = m_bus.Read(nameAddress);
                    const int patternAddress =
                        tile * 16 + ((renderAddress >> 12) & 0x7)
                        + (static_cast<int>(m_bgPage) << 12);
                    const int attributeAddress = 0x23C0
                        | (renderAddress & 0x0C00)
                        | ((renderAddress >> 4) & 0x38)
                        | ((renderAddress >> 2) & 0x07);
                    m_cachedBackgroundAddress = renderAddress;
                    m_cachedBackgroundPage = m_bgPage;
                    m_cachedBackgroundPatternLow = m_bus.Read(patternAddress);
                    m_cachedBackgroundPatternHigh = m_bus.Read(patternAddress + 8);
                    m_cachedBackgroundAttribute = m_bus.Read(attributeAddress);
                    m_backgroundCacheValid = true;
                }

                const int patternShift = 7 ^ renderFineX;
                bgColor = (m_cachedBackgroundPatternLow >> patternShift) & 1;
                bgColor |= ((m_cachedBackgroundPatternHigh >> patternShift) & 1) << 1;
                bgOpaque = bgColor;
                int shift = ((renderAddress >> 4) & 4) | (renderAddress & 2);
                bgColor |= ((m_cachedBackgroundAttribute >> shift) & 0x3) << 2;
            }

            if (m_widescreen)
            {
                if (hardwareX >= 0 && hardwareX < SCANLINE_VISIBLE_DOTS &&
                    (m_fineXScroll + hardwareX) % 8 == 7)
                {
                    if ((m_dataAddress & 0x001F) == 31)
                    {
                        m_dataAddress &= ~0x001F;
                        m_dataAddress ^= 0x0400;
                    }
                    else
                    {
                        m_dataAddress += 1;
                    }
                }

                if (renderFineX == 7)
                {
                    if ((m_wideDataAddress & 0x001F) == 31)
                    {
                        m_wideDataAddress &= ~0x001F;
                        m_wideDataAddress ^= 0x0400;
                    }
                    else
                    {
                        m_wideDataAddress += 1;
                    }
                }
            }
            else if (renderFineX == 7)
            {
                if ((m_dataAddress & 0x001F) == 31)
                {
                    m_dataAddress &= ~0x001F;
                    m_dataAddress ^= 0x0400;
                }
                else
                {
                    m_dataAddress += 1;
                }
            }
        }

        bool logicalBackgroundOpaque = bgOpaque;
        const int spriteZeroX = m_spriteMemory[3];
        const bool spriteZeroOverlap =
            m_spriteZeroOnScanline &&
            hardwareX >= spriteZeroX &&
            hardwareX < spriteZeroX + 8;
        if (m_widescreen && spriteZeroOverlap)
        {
            logicalBackgroundOpaque =
                m_showBackground &&
                (!m_hideEdgeBackground || (hardwareX >= 8 && hardwareX < SCANLINE_VISIBLE_DOTS)) &&
                hardwareX >= 0 && hardwareX < SCANLINE_VISIBLE_DOTS &&
                BackgroundPixelOpaque(
                    logicalAddress,
                    (m_fineXScroll + hardwareX) % 8);
        }

        if (m_showSprites && (!m_hideEdgeSprites || logicalX >= 8))
        {
            for (Byte i : m_scanlineSprites)
            {
                const int spr_x = m_spriteMemory[i * 4 + 3] +
                    (m_widescreen ? wideOffset : 0);

                if (0 > x - spr_x || x - spr_x >= 8)
                {
                    continue;
                }

                Byte spr_y = m_spriteMemory[i * 4 + 0] + 1;
                Byte tile = m_spriteMemory[i * 4 + 1];
                Byte attribute = m_spriteMemory[i * 4 + 2];

                int length = (m_longSprites) ? 16 : 8;

                int x_shift = (x - spr_x) % 8;
                int y_offset = (y - spr_y) % length;

                if ((attribute & 0x40) == 0)
                {
                    x_shift ^= 7;
                }
                if ((attribute & 0x80) != 0)
                {
                    y_offset ^= (length - 1);
                }

                Address addr = 0;

                if (!m_longSprites)
                {
                    addr = tile * 16 + y_offset;
                    if (m_sprPage == CharacterPage::HIGH)
                    {
                        addr += 0x1000;
                    }
                }
                else
                {
                    y_offset = (y_offset & 7) | ((y_offset & 8) << 1);
                    addr = (tile >> 1) * 32 + y_offset;
                    addr |= (tile & 1) << 12;
                }

                sprColor |= (m_bus.Read(addr) >> (x_shift)) & 1;
                sprColor |= ((m_bus.Read(addr + 8) >> (x_shift)) & 1) << 1;

                if (!(sprOpaque = sprColor))
                {
                    sprColor = 0;
                    continue;
                }

                sprColor |= 0x10;
                sprColor |= (attribute & 0x3) << 2;

                spriteForeground = !(attribute & 0x20);

                if (
                    !m_widescreen && !m_sprZeroHit && m_showBackground &&
                    i == 0 && sprOpaque && bgOpaque
                )
                {
                    m_sprZeroHit = true;
                }

                break;
            }
        }

        if (
            m_widescreen && !m_sprZeroHit &&
            m_showBackground && m_showSprites &&
            hardwareX >= 0 && hardwareX < SCANLINE_VISIBLE_DOTS &&
            (!m_hideEdgeBackground || hardwareX >= 8) &&
            (!m_hideEdgeSprites || hardwareX >= 8) &&
            spriteZeroOverlap &&
            logicalBackgroundOpaque &&
            SpritePixelOpaque(0, hardwareX, y)
        )
        {
            m_sprZeroHit = true;
        }

        Byte paletteAddr = bgColor;

        if (
            (!bgOpaque && sprOpaque) ||
            (bgOpaque && sprOpaque && spriteForeground)
        )
        {
            paletteAddr = sprColor;
        }
        else if (!bgOpaque && !sprOpaque)
        {
            paletteAddr = 0;
        }

        int index = y * NES_RENDER_WIDTH * 4 + x * 4;
        Uint32 color = NES_COLORS[m_bus.ReadPalette(paletteAddr)];

        m_buffer[index + 0] = (color >> 24) & 0xFF; // R
        m_buffer[index + 1] = (color >> 16) & 0xFF; // G
        m_buffer[index + 2] = (color >> 8) & 0xFF;  // B
        m_buffer[index + 3] = 0xFF;                 // A
        if (m_widescreen && m_cycle == SCANLINE_END_CYCLE)
        {
            const int finalPixel = index + 4;
            m_buffer[finalPixel + 0] = m_buffer[index + 0];
            m_buffer[finalPixel + 1] = m_buffer[index + 1];
            m_buffer[finalPixel + 2] = m_buffer[index + 2];
            m_buffer[finalPixel + 3] = m_buffer[index + 3];
        }
    }
    if (m_cycle == SCANLINE_VISIBLE_DOTS + 1 && m_showBackground)
    {
        if ((m_dataAddress & 0x7000) != 0x7000)
        {
            m_dataAddress += 0x1000;
        }
        else
        {
            m_dataAddress &= ~0x7000;
            int y = (m_dataAddress & 0x03E0) >> 5;

            if (y == 29)
            {
                y = 0;
                m_dataAddress ^= 0x0800;
            }
            else if (y == 31)
            {
                y = 0;
            }
            else
            {
                y++;
            }

            m_dataAddress = (m_dataAddress & ~0x03E0) | (y << 5);
        }
    }
    if (
        m_cycle == SCANLINE_VISIBLE_DOTS + 2 &&
        m_showBackground && m_showSprites
    )
    {
        m_dataAddress &= ~0x41F;
        m_dataAddress |= m_tempAddress & 0x41F;
    }

    if (m_cycle == 260 && m_showBackground && m_showSprites)
    {
        m_bus.ScanlineIRQ();
    }

    if (m_cycle >= SCANLINE_END_CYCLE)
    {
        m_scanlineSprites.resize(0);
        m_spriteZeroOnScanline = false;

        int range = 8;
        if (m_longSprites)
        {
            range = 16;
        }

        size_t j = 0;
        for (size_t i = m_spriteDataAddress / 4; i < 64; i++)
        {
            int diff = (m_scanline - m_spriteMemory[i * 4]);
            if (0 <= diff && diff < range)
            {
                if (j >= 8)
                {
                    m_spriteOverflow = true;
                    break;
                }
                m_scanlineSprites.push_back(i);
                if (i == 0)
                {
                    m_spriteZeroOnScanline = true;
                }
                j++;
            }
        }

        m_scanline++;
        m_cycle = 0;
    }

    if (m_scanline >= VISIBLE_SCANLINES)
    {
        m_pipelineState = State::POST_RENDER;
    }
}

///////////////////////////////////////////////////////////////////////////////
void PPU::PostRenderStep(void)
{
    // Check if we are at the end of the scanline
    if (m_cycle >= SCANLINE_END_CYCLE)
    {
        // If we are at the last visible scanline,
        // switch to vertical blank state
        m_scanline++;
        m_cycle = 0;
        m_pipelineState = State::VERTICAL_BLANK;

        // If we are at the last scanline, copy the buffer to the screen
        for (size_t i = 0; i < m_buffer.size(); i++)
        {
            m_screen[i] = m_buffer[i];
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
void PPU::VerticalBlankStep(void)
{
    // If we are in the vertical blank state, we need to handle the scanline
    if (m_cycle == 1 && m_scanline == VISIBLE_SCANLINES + 1)
    {
        // Set the vertical blank flag
        m_vblank = true;
        if (m_restoreWidescreen)
        {
            m_widescreen = true;
            m_restoreWidescreen = false;
        }
        if (m_generateInterrupt)
        {
            m_vblankCallback();
        }
    }

    // If we are at the end of the vertical blank scanline
    if (m_cycle >= SCANLINE_END_CYCLE)
    {
        m_scanline++;
        m_cycle = 0;
    }

    // If we have reached the end of the frame
    if (m_scanline >= FRAME_END_SCANLINE)
    {
        // Reset the scanline and cycle to start a new frame
        m_pipelineState = State::PRE_RENDER;
        m_scanline = 0;
        m_evenFrame = !m_evenFrame;
    }
}

///////////////////////////////////////////////////////////////////////////////
void PPU::SetVBlankCallback(std::function<void(void)> callback)
{
    m_vblankCallback = std::move(callback);
}

///////////////////////////////////////////////////////////////////////////////
void PPU::Control(Byte control)
{
    m_generateInterrupt = control & 0x80;
    m_longSprites = control & 0x20;
    m_bgPage = static_cast<CharacterPage>(!!(control & 0x10));
    m_sprPage = static_cast<CharacterPage>(!!(control & 0x8));

    if (control & 0x4)
    {
        m_dataAddrIncrement = 0x20;
    }
    else
    {
        m_dataAddrIncrement = 1;
    }

    m_tempAddress &= ~0xC00;
    m_tempAddress |= (control & 0x3) << 10;
}

///////////////////////////////////////////////////////////////////////////////
void PPU::SetMask(Byte mask)
{
    m_greyscaleMode = mask & 0x1;
    m_hideEdgeBackground = !(mask & 0x2);
    m_hideEdgeSprites = !(mask & 0x4);
    m_showBackground = mask & 0x8;
    m_showSprites = mask & 0x10;
}

///////////////////////////////////////////////////////////////////////////////
void PPU::SetOAMAddress(Byte address)
{
    m_spriteDataAddress = address;
}

///////////////////////////////////////////////////////////////////////////////
void PPU::SetDataAddress(Byte address)
{
    if (m_firstWrite)
    {
        m_tempAddress &= ~0xFF00;
        m_tempAddress |= (address & 0x3F) << 8;
        m_firstWrite = false;
    }
    else
    {
        m_tempAddress &= ~0xFF;
        m_tempAddress |= address;
        m_dataAddress = m_tempAddress;
        m_firstWrite = true;
    }
}

///////////////////////////////////////////////////////////////////////////////
void PPU::SetScroll(Byte scroll)
{
    if (m_firstWrite)
    {
        m_tempAddress &= ~0x1F;
        m_tempAddress |= (scroll >> 3) & 0x1F;
        m_fineXScroll  = scroll & 0x7;
        m_firstWrite = false;
    }
    else
    {
        m_tempAddress &= ~0x73E0;
        m_tempAddress |= ((scroll & 0x7) << 12) | ((scroll & 0xF8) << 2);
        m_firstWrite = true;
    }
}

///////////////////////////////////////////////////////////////////////////////
void PPU::SetData(Byte data)
{
    m_bus.Write(m_dataAddress, data);
    InvalidateBackgroundCache();
    m_dataAddress += m_dataAddrIncrement;
}

///////////////////////////////////////////////////////////////////////////////
void PPU::SetOAMData(Byte data)
{
    m_spriteMemory[(m_spriteDataAddress++)] = data;
}

///////////////////////////////////////////////////////////////////////////////
Byte PPU::GetStatus(void)
{
    Byte status = m_spriteOverflow << 5 | m_sprZeroHit << 6 | m_vblank << 7;

    m_vblank = false;
    m_firstWrite = true;

    return (status);
}

///////////////////////////////////////////////////////////////////////////////
Byte PPU::GetData(void)
{
    Byte data = m_bus.Read(m_dataAddress);

    m_dataAddress += m_dataAddrIncrement;
    if (m_dataAddress < 0x3F00)
    {
        std::swap(data, m_dataBuffer);
    }

    return (data);
}

///////////////////////////////////////////////////////////////////////////////
Byte PPU::GetOAMData(void)
{
    return (m_spriteMemory[m_spriteDataAddress]);
}

///////////////////////////////////////////////////////////////////////////////
void PPU::DoDMA(const Byte* pagePtr)
{
    std::memcpy(
        m_spriteMemory.data() + m_spriteDataAddress,
        pagePtr, 256 - m_spriteDataAddress
    );

    if (m_spriteDataAddress)
    {
        std::memcpy(
            m_spriteMemory.data(),
            pagePtr + (256 - m_spriteDataAddress), m_spriteDataAddress
        );
    }
}

} // !namespace NES
