#include "PixelFont.h"

namespace boilin
{
namespace
{

struct Glyph { juce::juce_wchar ch; const char* bits; };

const Glyph kGlyphs[] = {
    { 'A', " ### #   ##   #######   ##   ##   #" },
    { 'B', "#### #   ##   ##### #   ##   ##### " },
    { 'C', " #####    #    #    #    #     ####" },
    { 'D', "#### #   ##   ##   ##   ##   ##### " },
    { 'E', "######    #    #### #    #    #####" },
    { 'F', "######    #    #### #    #    #    " },
    { 'G', " #####    #    #  ###   ##   # ### " },
    { 'H', "#   ##   ##   #######   ##   ##   #" },
    { 'I', "#####  #    #    #    #    #  #####" },
    { 'J', "  ###    #    #    ##   ##   # ### " },
    { 'K', "#   ##  # # #  ##   # #  #  # #   #" },
    { 'L', "#    #    #    #    #    #    #####" },
    { 'M', "#   ### ### # ##   ##   ##   ##   #" },
    { 'N', "#   ###  ## # ##  ###   ##   ##   #" },
    { 'O', " ### #   ##   ##   ##   ##   # ### " },
    { 'P', "#### #   ##   ##### #    #    #    " },
    { 'Q', " ### #   ##   ##   ## # ##  #  ## #" },
    { 'R', "#### #   ##   ##### # #  #  # #   #" },
    { 'S', " #####    #     ###     #    ##### " },
    { 'T', "#####  #    #    #    #    #    #  " },
    { 'U', "#   ##   ##   ##   ##   ##   # ### " },
    { 'V', "#   ##   ##   ##   # # #  # #   #  " },
    { 'W', "#   ##   ##   ##   ## # ### ###   #" },
    { 'X', "#   ##   # # #   #   # # #   ##   #" },
    { 'Y', "#   ##   # # #   #    #    #    #  " },
    { 'Z', "#####    #   #   #   #   #    #####" },
    { '\'', "  #    #   #                       " },
    { '%', "##  ### #   #    #   #   # ## #  ##" },
    { '-', "               #####               " },
    { '0', " ### #   ##  ### # ###  ##   # ### " },
    { '1', "  #   ##    #    #    #    #   ### " },
    { '2', " ### #   #    #   #   #   #   #####" },
    { '3', "####     #    # ###     #    ##### " },
    { '4', "#   ##   ##   ######    #    #    #" },
    { '5', "######    ####     #    ##   # ### " },
    { '6', " ### #    #    #### #   ##   # ### " },
    { '7', "#####    #   #   #    #    #    #  " },
    { '8', " ### #   ##   # ### #   ##   # ### " },
    { '9', " ### #   ##   # ####    #    # ### " },
    { '+', "       #    #  #####  #    #       " },
    { '.', "                           #    #  " },
    { ':', "       #    #         #    #       " },
    { '?', " ### #   #   #   #    #         #  " },
    { '/', "    #   #   #    #   #   #    #    " },
    { '!', "  #    #    #    #         #       " },
    { ' ', "                                   " },
};

} // namespace

const char* PixelFont::rows (juce::juce_wchar character) noexcept
{
    if (character >= 'a' && character <= 'z')
        character = (juce::juce_wchar) (character - 'a' + 'A');
    for (const auto& glyph : kGlyphs)
        if (glyph.ch == character)
            return glyph.bits;
    return nullptr;
}

void PixelFont::draw (juce::Image::BitmapData& dest, const juce::String& text, int x, int y, juce::uint32 argb) noexcept
{
    const auto colour = juce::Colour (argb);
    int cursor = x;
    for (auto character : text)
    {
        if (const auto* bits = rows (character))
        {
            for (int row = 0; row < height; ++row)
            {
                const int py = y + row;
                if (py < 0 || py >= dest.height)
                    continue;
                for (int col = 0; col < 5; ++col)
                {
                    if (bits[row * 5 + col] != '#')
                        continue;
                    const int px = cursor + col;
                    if (px < 0 || px >= dest.width)
                        continue;
                    auto* pixel = reinterpret_cast<juce::PixelARGB*> (dest.getPixelPointer (px, py));
                    pixel->setARGB ((uint8_t) colour.getAlpha(), (uint8_t) colour.getRed(), (uint8_t) colour.getGreen(), (uint8_t) colour.getBlue());
                }
            }
        }
        cursor += 6;
    }
}

} // namespace boilin
