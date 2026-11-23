#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace nfl
{
struct Plugin
{
    juce::String id, name, series, type, category, description, notes, latest, installed;
    juce::StringArray tags;
    juce::Colour accent;
    juce::Image hero; // real editor render
    float focusX = 0.5f, focusY = 0.4f; // where the plugin's artwork sits in the render
    double sizeMB = 3.2;
    float progress = -1.0f; // >= 0 while the simulated install runs
    float hover = 0.0f;

    bool isInstalled() const { return installed.isNotEmpty(); }
    bool hasUpdate() const   { return isInstalled() && installed != latest; }
    bool busy() const        { return progress >= 0.0f; }
};

struct Series { juce::String id, name, description; };

inline juce::String normalise (juce::String s)
{
    return s.toLowerCase().replace (juce::String::fromUTF8 ("\xc3\xa9"), "e");
}

inline int editDistance (const juce::String& a, const juce::String& b)
{
    const int n = a.length(), m = b.length();
    std::vector<int> row ((size_t) m + 1);
    for (int j = 0; j <= m; ++j) row[(size_t) j] = j;
    for (int i = 1; i <= n; ++i)
    {
        int diagonal = row[0];
        row[0] = i;
        for (int j = 1; j <= m; ++j)
        {
            const int up = row[(size_t) j];
            row[(size_t) j] = juce::jmin (up + 1, row[(size_t) j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1));
            diagonal = up;
        }
    }
    return row[(size_t) m];
}

/** Catalog from the app's resources plus simulated install states. This UI build never touches the network or disk. */
class Model
{
public:
    Model()
    {
        const auto root = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::catalog_json, BinaryData::catalog_jsonSize));
        if (auto* list = root["series"].getArray())
            for (auto& s : *list)
                series.push_back ({ s["id"].toString(), s["name"].toString(), s["description"].toString() });

        if (auto* list = root["plugins"].getArray())
            for (auto& v : *list)
            {
                Plugin p;
                p.id = v["id"].toString();
                p.name = v["name"].toString();
                p.series = v["series"].toString();
                p.type = v["type"].toString();
                p.category = v["category"].toString();
                p.description = v["description"].toString();
                p.latest = v["version"].toString();
                p.notes = v["notes"].toString();
                if (auto* tags = v["tags"].getArray())
                    for (auto& t : *tags) p.tags.add (t.toString());
                p.accent = accentFor (p.id);
                static const std::map<juce::String, std::pair<float, float>> focus {
                    { "cutta", { 0.50f, 0.00f } }, { "sub", { 0.02f, 0.12f } }, { "irons", { 0.00f, 0.35f } },
                    { "pyre", { 0.02f, 0.55f } }, { "seance", { 0.50f, 0.18f } }, { "rot", { 0.02f, 0.38f } },
                    { "moth", { 0.02f, 0.40f } }, { "obelisk", { 0.02f, 0.50f } }, { "organum", { 0.06f, 0.35f } },
                    { "omen", { 0.05f, 0.40f } }, { "hydra", { 0.05f, 0.50f } }, { "lich", { 0.05f, 0.40f } },
                    { "vmc1", { 0.50f, 0.42f } } };
                if (const auto spot = focus.find (p.id); spot != focus.end())
                {
                    p.focusX = spot->second.first;
                    p.focusY = spot->second.second;
                }
                int heroSize = 0;
                if (const auto* heroData = BinaryData::getNamedResource ((p.id + "_png").toRawUTF8(), heroSize))
                    p.hero = juce::ImageFileFormat::loadFrom (heroData, (size_t) heroSize).convertedToFormat (juce::Image::ARGB);
                p.sizeMB = 3.0 + (double) (p.id.hashCode() & 9) / 10.0;
                p.installed = p.latest;
                if (p.id == "lich" || p.id == "organum" || p.id == "rot")
                    p.installed = {};
                if (p.id == "hydra" || p.id == "vmc1" || p.id == "moth")
                {
                    p.latest = "0.2.0";
                    p.notes = "Demo update: refined sound and faster loading.";
                }
                plugins.push_back (std::move (p));
            }
    }

    int updateCount() const
    {
        return (int) std::count_if (plugins.begin(), plugins.end(), [] (const Plugin& p) { return p.hasUpdate(); });
    }

    juce::String seriesName (const juce::String& id) const
    {
        for (auto& s : series) if (s.id == id) return s.name;
        return id;
    }

    void startInstall (int index) { if (! plugins[(size_t) index].busy()) plugins[(size_t) index].progress = 0.0f; }
    void uninstall (int index)    { plugins[(size_t) index].installed = {}; plugins[(size_t) index].progress = -1.0f; }
    void updateAll()              { for (auto& p : plugins) if (p.hasUpdate() && ! p.busy()) p.progress = 0.0f; }

    bool advance (float dt)
    {
        bool changed = false;
        for (auto& p : plugins)
            if (p.busy())
            {
                p.progress += dt / 2.2f;
                if (p.progress >= 1.0f)
                {
                    finished = p.name + (p.isInstalled() ? " updated to " : " installed, version ") + p.latest;
                    p.progress = -1.0f;
                    p.installed = p.latest;
                }
                changed = true;
            }
        return changed;
    }

    /** Indices ranked by relevance across all series. Tolerates accents and small typos. */
    std::vector<int> search (const juce::String& rawQuery) const
    {
        const auto query = normalise (rawQuery.trim());
        std::vector<std::pair<int, int>> ranked;
        for (int i = 0; i < (int) plugins.size(); ++i)
        {
            const int s = query.isEmpty() ? 1 : score (plugins[(size_t) i], query);
            if (s > 0) ranked.push_back ({ -s, i });
        }
        std::stable_sort (ranked.begin(), ranked.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        std::vector<int> out;
        for (auto& r : ranked) out.push_back (r.second);
        return out;
    }

    std::vector<Plugin> plugins;
    std::vector<Series> series;
    juce::String finished; // last completed job, consumed by the view

private:
    static int score (const Plugin& p, const juce::String& q)
    {
        const auto name = normalise (p.name);
        if (name.startsWith (q)) return 100;
        if (name.contains (q)) return 80;
        for (auto& t : p.tags)
        {
            const auto tag = normalise (t);
            if (tag.startsWith (q)) return 65;
            if (tag.contains (q)) return 55;
        }
        if (normalise (p.category).contains (q) || normalise (p.type).contains (q)) return 45;
        if (normalise (p.description).contains (q) || normalise (p.series).contains (q)) return 30;
        if (q.length() >= 3 && editDistance (name, q) <= (q.length() >= 6 ? 2 : 1)) return 25;
        for (auto& t : p.tags)
            if (q.length() >= 4 && editDistance (normalise (t), q) <= 1) return 20;
        return 0;
    }

    static juce::Colour accentFor (const juce::String& id)
    {
        static const std::map<juce::String, juce::uint32> accents {
            { "cutta", 0xffd21f2f }, { "sub", 0xff7b2fd0 }, { "irons", 0xfff06a1e }, { "pyre", 0xffffb42e },
            { "seance", 0xff8ef5d2 }, { "rot", 0xff9fd02e }, { "moth", 0xff9fe3dc }, { "obelisk", 0xff35e0c4 },
            { "organum", 0xff4f7dff }, { "omen", 0xffc9d6ff }, { "hydra", 0xffb4e61e }, { "lich", 0xff7f86ff },
            { "vmc1", 0xffffb238 } };
        const auto it = accents.find (id);
        return juce::Colour (it != accents.end() ? it->second : 0xff5b6cff);
    }
};
} // namespace nfl
