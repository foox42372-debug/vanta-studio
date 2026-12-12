// VANTA STUDIO - plattformunabhaengiger Kern (ohne Qt/libobs)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vanta {

struct Source { std::string name; bool visible = true; };
struct Scene  { std::string name; std::vector<Source> sources; };

// Szenenverwaltung: Namen sind eindeutig, der Index 'active' bleibt immer gueltig.
class SceneList {
public:
    bool add(const std::string& n) {
        if (n.empty() || find(n)) return false;
        scenes_.push_back({n, {}});
        return true;
    }
    bool rename(const std::string& from, const std::string& to) {
        auto i = find(from);
        if (!i || to.empty() || find(to)) return false;
        scenes_[*i].name = to;
        return true;
    }
    bool remove(const std::string& n) {
        auto i = find(n);
        if (!i) return false;
        scenes_.erase(scenes_.begin() + *i);
        if (active_ > *i || (active_ == scenes_.size() && active_ > 0)) --active_;
        return true;
    }
    bool activate(const std::string& n) {
        auto i = find(n);
        if (i) active_ = *i;
        return i.has_value();
    }
    Scene* active() { return scenes_.empty() ? nullptr : &scenes_[active_]; }
    std::size_t size() const { return scenes_.size(); }
private:
    std::optional<std::size_t> find(const std::string& n) const {
        for (std::size_t i = 0; i < scenes_.size(); ++i)
            if (scenes_[i].name == n) return i;
        return std::nullopt;
    }
    std::vector<Scene> scenes_;
    std::size_t active_ = 0;
};

inline bool moveSource(Scene& s, std::size_t from, std::size_t to) {
    if (from >= s.sources.size() || to >= s.sources.size()) return false;
    Source item = std::move(s.sources[from]);
    s.sources.erase(s.sources.begin() + from);
    s.sources.insert(s.sources.begin() + to, std::move(item));
    return true;
}

// Regler 0..100 % -> linearer Verstaerkungsfaktor (kubische Kennlinie).
inline float faderGain(int percent, bool muted) {
    if (muted) return 0.0f;
    float p = std::clamp(percent, 0, 100) / 100.0f;
    return p * p * p;
}

// Spitzenpegel in dBFS, Untergrenze -60 dB.
inline float peakDb(const std::vector<float>& samples) {
    float peak = 0.0f;
    for (float v : samples) peak = std::max(peak, std::fabs(v));
    return peak <= 0.001f ? -60.0f : 20.0f * std::log10(peak);
}

inline bool validRtmpUrl(const std::string& u) {
    for (std::string scheme : {"rtmp://", "rtmps://"})
        if (u.rfind(scheme, 0) == 0)
            return u.size() > scheme.size() && u[scheme.size()] != '/' &&
                   u.find_first_of(" \t\r\n") == std::string::npos;
    return false;
}

// Vor jedem Log-Eintrag aufrufen: ersetzt alle Vorkommen des Stream-Keys.
inline std::string redact(std::string line, const std::string& key) {
    if (key.empty()) return line;
    for (auto p = line.find(key); p != std::string::npos; p = line.find(key, p + 3))
        line.replace(p, key.size(), "***");
    return line;
}

} // namespace vanta
