# Stand und Plan (Version 0.2.0)

"Automatisch" = vom Selbsttest im Windows-Build geprueft. "Ungeprueft" = programmiert, aber noch nie mit echter Hardware/Plattform getestet.

## Funktionen
| Funktion | Stand |
|---|---|
| Installation, Modulstart, Video | automatisch |
| Szenen anlegen, loeschen (inkl. Mixer), speichern | automatisch |
| Aufnahme MP4 und MKV mit Video- und Audiospur | automatisch (ohne Bildinhalt/hoerbaren Ton) |
| RTMP-Streaming an zwei Ziele gleichzeitig | automatisch (lokale Testserver) |
| Stream-Key nicht im Log | automatisch |
| Bildschirm, Fenster, Spiel, Webcam, Bild, Medien | ungeprueft |
| Mikrofon, Desktop-Audio, Pegel, Mute, Mithoeren, Rauschfilter | ungeprueft |
| Twitch / YouTube (echter Dienst) | ungeprueft |
| Uebergaenge, Hotkeys, Statistiken, Wiederverbindung | ungeprueft |
| Aufloesung, FPS, Bitrate, Einstellungen | ungeprueft |

## Fehlt
- Anmeldung bei Twitch/YouTube, Titel und Kategorie (braucht eigene Client-IDs)
- Quellen mit der Maus verschieben und skalieren
- GPU-Encoder (NVENC, AMF, QuickSync)
- Code-Signatur (kostenpflichtiges Zertifikat)
- Android-App und Fernsteuer-Schnittstelle

## Plan
1. Test auf echtem PC, gefundene Fehler beheben (hat Vorrang)
2. Maus-Bearbeitung in der Vorschau, Quellen umbenennen
3. GPU-Encoder mit x264 als Rueckfall
4. Twitch-/YouTube-Anmeldung (OAuth), Titel, Kategorie
5. Fernsteuer-Schnittstelle: WebSocket, nur im lokalen Netz, standardmaessig aus, Kopplung per Einmal-Code, verschluesselt; Stream-Keys werden nie uebertragen
6. Android-App als eigenes Projekt (Kotlin): Status, Szenen, Mikrofon, ausgewaehlte Einstellungen. Fuer den Play Store: Entwicklerkonto, signiertes App Bundle, Datenschutzerklaerung; neue private Konten muessen vorab einen geschlossenen Test durchfuehren.
