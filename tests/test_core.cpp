#include "vanta_core.hpp"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
using namespace vanta;

int main() {
    SceneList s;
    CHECK(s.active() == nullptr);
    CHECK(s.add("Start") && s.add("Spiel") && s.add("Pause"));
    CHECK(!s.add("Start") && !s.add(""));
    CHECK(s.activate("Pause"));
    CHECK(s.remove("Start") && s.active()->name == "Pause");
    CHECK(s.remove("Pause") && s.active()->name == "Spiel");
    CHECK(!s.rename("Spiel", "") && s.rename("Spiel", "Game"));
    CHECK(s.remove("Game") && s.active() == nullptr && s.size() == 0);

    Scene sc{"A", {{"Cam"}, {"Bild"}, {"Game"}}};
    CHECK(moveSource(sc, 2, 0) && sc.sources[0].name == "Game" && sc.sources[2].name == "Bild");
    CHECK(!moveSource(sc, 3, 0));

    CHECK(faderGain(100, false) == 1.0f && faderGain(0, false) == 0.0f);
    CHECK(faderGain(150, false) == 1.0f && faderGain(80, true) == 0.0f);
    CHECK(std::fabs(faderGain(50, false) - 0.125f) < 1e-6f);
    CHECK(peakDb({}) == -60.0f && std::fabs(peakDb({0.1f, -0.5f}) + 6.0206f) < 0.001f);

    CHECK(validRtmpUrl("rtmp://server/live") && validRtmpUrl("rtmps://a.b:443/x"));
    CHECK(!validRtmpUrl("http://a") && !validRtmpUrl("rtmp://") && !validRtmpUrl("rtmp:///x"));
    CHECK(redact("url/abc123 abc123", "abc123") == "url/*** ***");
    CHECK(redact("a**b", "*") == "a******b");
    CHECK(redact("x", "") == "x");
    std::puts("Alle Tests bestanden.");
}
