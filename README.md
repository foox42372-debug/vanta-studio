# VANTA STUDIO - Stand: nur Kernlogik

Dies ist NICHT die fertige App. Keine Oberflaeche, kein Streaming, keine Aufnahme,
keine Audiogeraete, keine Setup.exe.

Vorhanden und unter Linux getestet: Szenen/Quellen, Regler-Kennlinie, Pegelberechnung,
RTMP-URL-Pruefung, Entfernen des Stream-Keys aus Logzeilen.

Test: cmake -B build && cmake --build build && ctest --test-dir build

Geplant: Qt 6 + libobs (GPL-2.0-or-later, die App muss dann ebenfalls unter GPL stehen),
Windows DPAPI fuer Stream-Keys, Installer, Build ueber GitHub Actions (Windows).
