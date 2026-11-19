#pragma once
#include "Sdf.h"

/** 19" faceplate renderer: powder-coated sheet with orange-peel bump, edge bevels, slotted rack holes showing the
    rack rail behind, silkscreen ink with a hint of relief, smudges in the gloss, and the rack around it. */
namespace sui
{
struct PanelSpec
{
    int W = 1280, H = 354;
    float inset = 1.5f;                  // dark rack visible around the sheet
    float corner = 2.5f;
    V3 paint = hexLin (0x8e9695);
    float paintRough = 0.52f;
    V3 ink = hexLin (0x161616);           // fallback; the mask's own colour is used where present
    std::vector<juce::Rectangle<float>> rackSlots;   // logical
    struct Hole { float x, y, r; };
    std::vector<Hole> holes;                          // round cutouts (trim pots, meter window ...)
    V3 camera { 640, 177, 2600 };
    uint32_t seed = 1;
};

/** inkMask: ARGB image of the same pixel size (alpha = ink coverage), drawn in logical coords x scale. */
inline juce::Image renderPanel (const PanelSpec& ps, float scale, const juce::Image& inkMask)
{
    const int w = (int) std::ceil ((float) ps.W * scale), h = (int) std::ceil ((float) ps.H * scale);
    juce::Image img (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
    const auto& R = rig();
    const float inv = 1.0f / scale;
    const float cx = (float) ps.W * 0.5f, cy = (float) ps.H * 0.5f;
    const float hwP = (float) ps.W * 0.5f - ps.inset, hhP = (float) ps.H * 0.5f - ps.inset;

    std::unique_ptr<juce::Image::BitmapData> mask;
    if (inkMask.isValid()) mask = std::make_unique<juce::Image::BitmapData> (const_cast<juce::Image&> (inkMask), juce::Image::BitmapData::readOnly);
    auto inkAt = [&] (int x, int y) -> float
    {
        if (mask == nullptr) return 0.0f;
        x = std::clamp (x, 0, mask->width - 1); y = std::clamp (y, 0, mask->height - 1);
        return reinterpret_cast<const juce::PixelARGB*> (mask->getPixelPointer (x, y))->getAlpha() / 255.0f;
    };

    auto plateD = [&] (float x, float y) { return sdRoundRect (x - cx, y - cy, hwP, hhP, ps.corner); };
    auto openD = [&] (float x, float y) // < 0 inside a cutout
    {
        float d = 1.0e9f;
        for (auto& r : ps.rackSlots)
            d = std::min (d, sdRoundRect (x - r.getCentreX(), y - r.getCentreY(), r.getWidth() * 0.5f, r.getHeight() * 0.5f, r.getHeight() * 0.5f));
        for (auto& hl : ps.holes) d = std::min (d, sdCircle (x - hl.x, y - hl.y, hl.r));
        return d;
    };
    // sheet surface distance: inside the plate and outside every cutout
    auto sheetD = [&] (float x, float y) { return std::max (plateD (x, y), -openD (x, y)); };

    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    parallelRows (h, [&] (int py)
    {
        for (int px = 0; px < w; ++px)
        {
            const float x = ((float) px + 0.5f) * inv, y = ((float) py + 0.5f) * inv;
            const float sd = sheetD (x, y);
            const V3 v = normalize (ps.camera - V3 (x, y, 0.0f));

            if (sd > 0.0f)
            {
                // behind the sheet: rack rail / darkness, lit only where the key light passes the cutout
                const float depth = 7.0f;
                const float lx = x + R.key.x / R.key.z * depth, ly = y + R.key.y / R.key.z * depth;
                const float lit = smooth (0.5f, -1.5f, sheetD (lx, ly) > 0.0f ? -openD (lx, ly) : 1.0f);
                const bool behindPlate = plateD (x, y) > 0.0f;
                V3 c;
                if (behindPlate)
                {
                    // the rack around the faceplate: dark, with the plate's shadow
                    const float sh = smooth (0.0f, 9.0f, plateD (x - 2.0f, y - 4.0f));
                    c = V3 (0.012f, 0.012f, 0.013f) * (0.35f + 0.65f * sh);
                }
                else
                {
                    const float n = fbm (x * 0.5f, y * 0.5f, 3, ps.seed + 40u);
                    Mat rail; rail.albedo = V3 (0.16f, 0.165f, 0.17f) * (0.8f + 0.4f * n); rail.metal = 0.6f; rail.rough = 0.5f;
                    // threaded hole in the rail behind each slot centre
                    for (auto& r : ps.rackSlots)
                        if (len2 (x - r.getCentreX(), y - r.getCentreY()) < 3.4f) rail.albedo = V3 (0.01f);
                    c = shade (rail, { 0, 0, 1 }, v, lit, 0.55f) * 0.55f;
                }
                const auto c8 = toSrgb8 (c, R.exposure);
                putPixel (bd, px, py, c8.r / 255.0f, c8.g / 255.0f, c8.b / 255.0f, 1.0f);
                continue;
            }

            // normal: edge bevel + orange peel + ink relief
            V3 n (0, 0, 1);
            const float inside = -sd;
            if (inside < 2.2f)
            {
                const float e = 0.3f;
                const float gx = sheetD (x + e, y) - sheetD (x - e, y), gy = sheetD (x, y + e) - sheetD (x, y - e);
                const float gl = std::max (1.0e-4f, len2 (gx, gy));
                const float tilt = (1.0f - inside / 2.2f);
                n = normalize ({ gx / gl * tilt * 1.1f, gy / gl * tilt * 1.1f, 1.0f });
            }
            const float bs = 1.15f, be = 0.35f;
            const float b0 = fbm (x * bs, y * bs, 3, ps.seed);
            const float bx = fbm ((x + be) * bs, y * bs, 3, ps.seed), by = fbm (x * bs, (y + be) * bs, 3, ps.seed);
            n = normalize (n + V3 (-(bx - b0) * 0.55f, -(by - b0) * 0.55f, 0.0f));

            const int mx = px, my = py;
            const float ink = inkAt (mx, my);
            V3 inkCol = ps.ink;
            if (ink > 0.02f && mask != nullptr)
            {
                // the mask carries the ink colour (black, red ...): unpremultiply and linearise
                const auto* mp = reinterpret_cast<const juce::PixelARGB*> (mask->getPixelPointer (mx, my));
                const float ia = 1.0f / (float) mp->getAlpha();
                inkCol = V3 (srgbToLinear (mp->getRed() * ia), srgbToLinear (mp->getGreen() * ia), srgbToLinear (mp->getBlue() * ia));
            }
            if (ink > 0.0f || inkAt (mx + 1, my) > 0.0f || inkAt (mx, my + 1) > 0.0f)
            {
                const float ix = inkAt (mx + 1, my) - inkAt (mx - 1, my), iy = inkAt (mx, my + 1) - inkAt (mx, my - 1);
                n = normalize (n + V3 (-ix * 0.22f, -iy * 0.22f, 0.0f));
            }

            // albedo: powder grain + large blotches; ink on top
            const float blotch = fbm (x * 0.012f, y * 0.03f, 3, ps.seed + 7u);
            const float grain = hash01 ((int) (x * 3.0f), (int) (y * 3.0f), ps.seed + 3u);
            V3 alb = ps.paint * (0.955f + 0.07f * blotch + 0.025f * (grain - 0.5f));
            float rough = ps.paintRough + 0.12f * (fbm (x * 0.018f, y * 0.022f, 3, ps.seed + 11u) - 0.5f);
            // handling wear: slightly darker, glossier around the knobs' height band
            alb = mix (alb, inkCol, ink * 0.94f);
            rough = mixf (rough, 0.36f, ink);

            Mat m; m.albedo = alb; m.rough = rough; m.f0 = 0.045f;
            // faint sheet edge darkening (powder builds up thinner at the edge)
            const float edgeAo = 0.88f + 0.12f * smooth (0.0f, 6.0f, inside);
            const V3 c = shade (m, n, v, 1.0f, edgeAo);
            const auto c8 = toSrgb8 (c, R.exposure);
            putPixel (bd, px, py, c8.r / 255.0f, c8.g / 255.0f, c8.b / 255.0f, 1.0f);
        }
    });
    return img;
}
} // namespace sui
