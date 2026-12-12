// libobs-Anbindung: Start, Module, Szenen, Audio, Ausgaben, Speichern.
#pragma once
#include <obs.h>
#include <util/base.h>
#include <QtCore>
#include <atomic>
#include <memory>
#include <vector>
#include <windows.h>
#include <dpapi.h>
#include "vanta_core.hpp"

inline QByteArray u(const QString &s) { return s.toUtf8(); }
inline QString q(const char *s) { return QString::fromUtf8(s ? s : ""); }

// ---- Stream-Keys: Windows DPAPI (an das Benutzerkonto gebunden) ----
inline QByteArray dpapi(const QByteArray &in, bool encrypt)
{
    if (in.isEmpty()) return {};
    DATA_BLOB src{DWORD(in.size()), reinterpret_cast<BYTE *>(const_cast<char *>(in.data()))}, dst{};
    BOOL ok = encrypt ? CryptProtectData(&src, L"VantaStudio", nullptr, nullptr, nullptr, 0, &dst)
                      : CryptUnprotectData(&src, nullptr, nullptr, nullptr, nullptr, 0, &dst);
    if (!ok) return {};
    QByteArray out(reinterpret_cast<char *>(dst.pbData), int(dst.cbData));
    LocalFree(dst.pbData);
    return out;
}

// ---- Log ohne Stream-Keys ----
struct Log {
    static inline QMutex mutex;
    static inline QFile file;
    static inline QStringList secrets;
    static void handler(int, const char *fmt, va_list args, void *)
    {
        char buf[4096];
        vsnprintf(buf, sizeof buf, fmt, args);
        std::string line = buf;
        QMutexLocker lock(&mutex);
        for (const QString &s : secrets) line = vanta::redact(line, s.toStdString());
        if (file.isOpen()) { file.write(line.c_str()); file.write("\n"); file.flush(); }
    }
};

struct SceneEntry { obs_scene_t *scene; };

struct AudioEntry {
    obs_source_t *source = nullptr;
    obs_volmeter_t *meter = nullptr;
    std::atomic<float> db{-60.0f};
    int percent = 100;

    static void level(void *p, const float *, const float peak[MAX_AUDIO_CHANNELS], const float *)
    {
        float v = qMax(peak[0], peak[1]);
        static_cast<AudioEntry *>(p)->db = v < -60.0f ? -60.0f : v;
    }
    void setVolume(int pct) { percent = pct; obs_source_set_volume(source, vanta::faderGain(pct, false)); }
    bool noiseSuppression() const
    {
        obs_source_t *f = obs_source_get_filter_by_name(source, "vanta-ns");
        obs_source_release(f);
        return f != nullptr;
    }
    void setNoiseSuppression(bool on)
    {
        obs_source_t *f = obs_source_get_filter_by_name(source, "vanta-ns");
        if (on && !f) {
            f = obs_source_create_private("noise_suppress_filter_v2", "vanta-ns", nullptr);
            if (f) obs_source_filter_add(source, f);
        } else if (!on && f) {
            obs_source_filter_remove(source, f);
        }
        obs_source_release(f);
    }
    ~AudioEntry()
    {
        obs_volmeter_remove_callback(meter, level, this);
        obs_volmeter_destroy(meter);
        obs_source_release(source);
    }
};

struct StreamTarget {
    QString name, server, key;
    obs_output_t *output = nullptr;
    obs_service_t *service = nullptr;
};

class Engine {
public:
    std::vector<SceneEntry> scenes;
    std::vector<std::unique_ptr<AudioEntry>> audio;
    std::vector<StreamTarget> streams;
    int current = 0;
    obs_source_t *transition = nullptr;
    bool fade = true, loading = false;
    int fadeMs = 300;
    bool videoOk = false;
    QString configDir, lastError;
    obs_output_t *recording = nullptr;
    obs_encoder_t *streamVideo = nullptr, *streamAudio = nullptr, *recVideo = nullptr, *recAudio = nullptr;

    bool start(const QString &dir)
    {
        configDir = dir;
        QDir().mkpath(dir);
        Log::file.setFileName(dir + "/vanta.log");
        (void)Log::file.open(QIODevice::WriteOnly | QIODevice::Truncate);
        base_set_log_handler(Log::handler, nullptr);
        if (!obs_startup("de-DE", u(dir), nullptr)) { lastError = "libobs konnte nicht gestartet werden."; return false; }
        obs_audio_info ai{48000, SPEAKERS_STEREO};
        if (!obs_reset_audio(&ai)) { lastError = "Audiosystem konnte nicht gestartet werden."; return false; }
        return true;
    }

    bool resetVideo(int width, int height, int fps)
    {
        obs_video_info v{};
        v.graphics_module = "libobs-d3d11";
        v.fps_num = fps;
        v.fps_den = 1;
        v.base_width = v.output_width = width;
        v.base_height = v.output_height = height;
        v.output_format = VIDEO_FORMAT_NV12;
        v.gpu_conversion = true;
        v.colorspace = VIDEO_CS_709;
        v.range = VIDEO_RANGE_PARTIAL;
        v.scale_type = OBS_SCALE_BICUBIC;
        int r = obs_reset_video(&v);
        videoOk = r == OBS_VIDEO_SUCCESS;
        if (!videoOk) lastError = QString("Video konnte nicht gestartet werden (Code %1). Grafiktreiber pruefen.").arg(r);
        return videoOk;
    }

    QStringList loadModules()
    {
        QStringList failed;
        for (const char *name : {"win-capture", "win-wasapi", "win-dshow", "image-source", "obs-ffmpeg", "obs-x264",
                                 "obs-outputs", "rtmp-services", "obs-filters", "obs-transitions"}) {
            obs_module_t *m = nullptr;
            QByteArray dll = QByteArray("../../core/") + name + "/" + name + ".dll";
            QByteArray data = QByteArray("../../core/") + name + "/data";
            if (obs_open_module(&m, dll, data) != MODULE_SUCCESS || !obs_init_module(m)) failed << name;
        }
        obs_post_load_modules();
        return failed;
    }

    // ---- Szenen ----
    obs_scene_t *scene() { return scenes.empty() ? nullptr : scenes[current].scene; }
    QString sceneName(int i) const { return q(obs_source_get_name(obs_scene_get_source(scenes[i].scene))); }
    static bool nameTaken(const QString &n)
    {
        obs_source_t *s = obs_get_source_by_name(u(n));
        obs_source_release(s);
        return s != nullptr;
    }
    static QString uniqueName(const QString &base)
    {
        QString n = base;
        for (int i = 2; nameTaken(n); ++i) n = QString("%1 %2").arg(base).arg(i);
        return n;
    }
    void addScene(const QString &name)
    {
        scenes.push_back({obs_scene_create(u(uniqueName(name)))});
        select(int(scenes.size()) - 1);
    }
    void select(int i)
    {
        if (i < 0 || i >= int(scenes.size())) return;
        current = i;
        obs_source_t *target = obs_scene_get_source(scenes[i].scene);
        if (!transition) {
            transition = obs_source_create_private("fade_transition", "vanta-fade", nullptr);
            if (transition) obs_set_output_source(0, transition);
        }
        if (!transition) obs_set_output_source(0, target);
        else if (fade && !loading) obs_transition_start(transition, OBS_TRANSITION_MODE_AUTO, uint32_t(fadeMs), target);
        else obs_transition_set(transition, target);
    }
    void removeScene(int i)
    {
        if (scenes.size() < 2 || i < 0 || i >= int(scenes.size())) return;
        obs_scene_t *old = scenes[i].scene;
        scenes.erase(scenes.begin() + i);
        select(qMin(i, int(scenes.size()) - 1));
        for (obs_sceneitem_t *it : items(old)) removeItem(it); // entfernt auch Mixer-Eintraege
        obs_source_remove(obs_scene_get_source(old));
        obs_scene_release(old);
    }
    // Reihenfolge: unterste Ebene zuerst.
    static std::vector<obs_sceneitem_t *> items(obs_scene_t *s)
    {
        std::vector<obs_sceneitem_t *> list;
        if (s) obs_scene_enum_items(s, [](obs_scene_t *, obs_sceneitem_t *it, void *p) {
            static_cast<std::vector<obs_sceneitem_t *> *>(p)->push_back(it);
            return true;
        }, &list);
        return list;
    }
    static void place(obs_sceneitem_t *item, float x, float y, float w, float h)
    {
        vec2 pos, size;
        vec2_set(&pos, x, y);
        vec2_set(&size, w, h);
        obs_sceneitem_set_pos(item, &pos);
        obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
        obs_sceneitem_set_bounds(item, &size);
    }
    obs_sceneitem_t *addSource(const char *id, const QString &label)
    {
        obs_source_t *src = obs_source_create(id, u(uniqueName(label)), nullptr, nullptr);
        if (!src) return nullptr;
        obs_sceneitem_t *item = obs_scene_add(scene(), src);
        obs_video_info v{};
        obs_get_video_info(&v);
        float w = float(v.base_width), h = float(v.base_height);
        if (QByteArray(id) == "dshow_input") place(item, w * 0.72f, h * 0.72f, w * 0.26f, h * 0.26f);
        else place(item, 0, 0, w, h);
        if (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) addAudio(obs_source_get_ref(src));
        obs_source_release(src);
        return item;
    }
    void removeItem(obs_sceneitem_t *item)
    {
        obs_source_t *src = obs_sceneitem_get_source(item);
        for (size_t i = 0; i < audio.size(); ++i)
            if (audio[i]->source == src) { audio.erase(audio.begin() + i); break; }
        obs_sceneitem_remove(item);
    }

    // ---- Audio ----
    AudioEntry *addAudio(obs_source_t *src) // uebernimmt die Referenz
    {
        auto a = std::make_unique<AudioEntry>();
        a->source = src;
        a->meter = obs_volmeter_create(OBS_FADER_LOG);
        obs_volmeter_attach_source(a->meter, src);
        obs_volmeter_add_callback(a->meter, AudioEntry::level, a.get());
        audio.push_back(std::move(a));
        return audio.back().get();
    }
    bool isGlobal(obs_source_t *s) const
    {
        QByteArray id = obs_source_get_id(s);
        return id == "wasapi_input_capture" || id == "wasapi_output_capture";
    }
    // Globale Audiogeraete liegen auf den Ausgabekanaelen ab 1.
    void routeAudio()
    {
        uint32_t ch = 1;
        for (auto &a : audio)
            if (isGlobal(a->source) && ch < MAX_CHANNELS) obs_set_output_source(ch++, a->source);
        while (ch < MAX_CHANNELS) obs_set_output_source(ch++, nullptr);
    }
    AudioEntry *addDevice(const char *id, const QString &label)
    {
        obs_source_t *src = obs_source_create(id, u(uniqueName(label)), nullptr, nullptr);
        if (!src) return nullptr;
        AudioEntry *a = addAudio(src);
        routeAudio();
        return a;
    }
    void removeDevice(size_t i)
    {
        if (i >= audio.size() || !isGlobal(audio[i]->source)) return;
        std::unique_ptr<AudioEntry> gone = std::move(audio[i]);
        audio.erase(audio.begin() + i);
        routeAudio();
    }

    // ---- Speichern / Laden (keine Stream-Keys) ----
    void save()
    {
        obs_data_t *root = obs_data_create();
        obs_data_array_t *sa = obs_data_array_create();
        for (auto &s : scenes) {
            obs_data_t *sd = obs_data_create();
            obs_data_set_string(sd, "name", obs_source_get_name(obs_scene_get_source(s.scene)));
            obs_data_array_t *ia = obs_data_array_create();
            for (obs_sceneitem_t *it : items(s.scene)) {
                obs_data_t *d = obs_data_create();
                obs_data_t *src = obs_save_source(obs_sceneitem_get_source(it));
                vec2 pos, size;
                obs_sceneitem_get_pos(it, &pos);
                obs_sceneitem_get_bounds(it, &size);
                obs_data_set_obj(d, "source", src);
                obs_data_set_bool(d, "visible", obs_sceneitem_visible(it));
                obs_data_set_double(d, "x", pos.x);
                obs_data_set_double(d, "y", pos.y);
                obs_data_set_double(d, "w", size.x);
                obs_data_set_double(d, "h", size.y);
                obs_data_array_push_back(ia, d);
                obs_data_release(src);
                obs_data_release(d);
            }
            obs_data_set_array(sd, "items", ia);
            obs_data_array_push_back(sa, sd);
            obs_data_array_release(ia);
            obs_data_release(sd);
        }
        obs_data_array_t *aa = obs_data_array_create();
        for (auto &a : audio) {
            obs_data_t *d = obs_data_create();
            obs_data_set_string(d, "name", obs_source_get_name(a->source));
            obs_data_set_int(d, "percent", a->percent);
            obs_data_set_bool(d, "muted", obs_source_muted(a->source));
            obs_data_set_int(d, "monitor", obs_source_get_monitoring_type(a->source));
            if (isGlobal(a->source)) {
                obs_data_t *src = obs_save_source(a->source);
                obs_data_set_obj(d, "source", src);
                obs_data_release(src);
            }
            obs_data_array_push_back(aa, d);
            obs_data_release(d);
        }
        obs_data_set_array(root, "scenes", sa);
        obs_data_set_array(root, "audio", aa);
        obs_data_set_int(root, "current", current);
        obs_data_save_json_safe(root, u(configDir + "/scenes.json"), "tmp", "bak");
        obs_data_array_release(sa);
        obs_data_array_release(aa);
        obs_data_release(root);
    }

    void load()
    {
        loading = true;
        obs_data_t *root = obs_data_create_from_json_file_safe(u(configDir + "/scenes.json"), "bak");
        if (root) {
            obs_data_array_t *sa = obs_data_get_array(root, "scenes");
            for (size_t i = 0; i < obs_data_array_count(sa); ++i) {
                obs_data_t *sd = obs_data_array_item(sa, i);
                addScene(q(obs_data_get_string(sd, "name")));
                obs_data_array_t *ia = obs_data_get_array(sd, "items");
                for (size_t k = 0; k < obs_data_array_count(ia); ++k) {
                    obs_data_t *d = obs_data_array_item(ia, k);
                    obs_data_t *sdata = obs_data_get_obj(d, "source");
                    if (obs_source_t *src = obs_load_source(sdata)) {
                        obs_sceneitem_t *it = obs_scene_add(scene(), src);
                        place(it, float(obs_data_get_double(d, "x")), float(obs_data_get_double(d, "y")),
                              float(obs_data_get_double(d, "w")), float(obs_data_get_double(d, "h")));
                        obs_sceneitem_set_visible(it, obs_data_get_bool(d, "visible"));
                        if (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) addAudio(obs_source_get_ref(src));
                        obs_source_load(src);
                        obs_source_release(src);
                    }
                    obs_data_release(sdata);
                    obs_data_release(d);
                }
                obs_data_array_release(ia);
                obs_data_release(sd);
            }
            obs_data_array_t *aa = obs_data_get_array(root, "audio");
            for (size_t i = 0; i < obs_data_array_count(aa); ++i) {
                obs_data_t *d = obs_data_array_item(aa, i);
                AudioEntry *entry = nullptr;
                if (obs_data_t *sdata = obs_data_get_obj(d, "source")) {
                    if (obs_source_t *src = obs_load_source(sdata)) { entry = addAudio(src); obs_source_load(src); }
                    obs_data_release(sdata);
                } else {
                    for (auto &a : audio)
                        if (q(obs_source_get_name(a->source)) == q(obs_data_get_string(d, "name"))) entry = a.get();
                }
                if (entry) {
                    entry->setVolume(int(obs_data_get_int(d, "percent")));
                    obs_source_set_muted(entry->source, obs_data_get_bool(d, "muted"));
                    obs_source_set_monitoring_type(entry->source, obs_monitoring_type(obs_data_get_int(d, "monitor")));
                }
                obs_data_release(d);
            }
            int cur = int(obs_data_get_int(root, "current"));
            obs_data_array_release(sa);
            obs_data_array_release(aa);
            obs_data_release(root);
            select(cur);
        }
        loading = false;
        if (scenes.empty()) {
            addScene("Szene 1");
            addDevice("wasapi_output_capture", "Desktop-Audio");
            addDevice("wasapi_input_capture", "Mikrofon");
        }
        routeAudio();
    }

    // ---- Encoder und Ausgaben ----
    static obs_encoder_t *videoEncoder(const char *name, obs_data_t *s)
    {
        obs_data_set_int(s, "keyint_sec", 2);
        obs_data_set_string(s, "preset", "veryfast");
        obs_encoder_t *e = obs_video_encoder_create("obs_x264", name, s, nullptr);
        obs_data_release(s);
        obs_encoder_set_video(e, obs_get_video());
        return e;
    }
    static obs_encoder_t *audioEncoder(const char *name)
    {
        obs_data_t *s = obs_data_create();
        obs_data_set_int(s, "bitrate", 160);
        obs_encoder_t *e = obs_audio_encoder_create("ffmpeg_aac", name, s, 0, nullptr);
        obs_data_release(s);
        obs_encoder_set_audio(e, obs_get_audio());
        return e;
    }

    bool streaming() const
    {
        for (auto &t : streams)
            if (t.output && obs_output_active(t.output)) return true;
        return false;
    }
    bool isRecording() const { return recording && obs_output_active(recording); }

    void releaseStreams()
    {
        for (auto &t : streams) {
            obs_output_release(t.output);
            obs_service_release(t.service);
        }
        streams.clear();
        obs_encoder_release(streamVideo);
        obs_encoder_release(streamAudio);
        streamVideo = streamAudio = nullptr;
    }

    bool startStreams(std::vector<StreamTarget> targets, int bitrate, QStringList &errors)
    {
        if (!videoOk || streaming()) return false;
        releaseStreams();
        obs_data_t *s = obs_data_create();
        obs_data_set_int(s, "bitrate", bitrate);
        obs_data_set_string(s, "rate_control", "CBR");
        streamVideo = videoEncoder("vanta-stream-video", s);
        streamAudio = audioEncoder("vanta-stream-audio");
        bool any = false;
        for (StreamTarget t : targets) {
            obs_data_t *sd = obs_data_create();
            obs_data_set_string(sd, "server", u(t.server));
            obs_data_set_string(sd, "key", u(t.key));
            t.service = obs_service_create("rtmp_custom", u(t.name), sd, nullptr);
            obs_data_release(sd);
            t.output = obs_output_create("rtmp_output", u(t.name), nullptr, nullptr);
            obs_output_set_video_encoder(t.output, streamVideo);
            obs_output_set_audio_encoder(t.output, streamAudio, 0);
            obs_output_set_service(t.output, t.service);
            obs_output_set_reconnect_settings(t.output, 20, 5);
            if (obs_output_start(t.output)) any = true;
            else errors << t.name + ": " + q(obs_output_get_last_error(t.output));
            streams.push_back(t);
        }
        return any;
    }
    void stopStreams()
    {
        for (auto &t : streams)
            if (t.output) obs_output_stop(t.output);
    }

    bool startRecording(const QString &path, int crf)
    {
        if (!videoOk || isRecording()) return false;
        releaseRecording();
        obs_data_t *s = obs_data_create();
        obs_data_set_string(s, "rate_control", "CRF");
        obs_data_set_int(s, "crf", crf);
        recVideo = videoEncoder("vanta-rec-video", s);
        recAudio = audioEncoder("vanta-rec-audio");
        obs_data_t *o = obs_data_create();
        obs_data_set_string(o, "path", u(path));
        recording = obs_output_create("ffmpeg_muxer", "vanta-recording", o, nullptr);
        obs_data_release(o);
        obs_output_set_video_encoder(recording, recVideo);
        obs_output_set_audio_encoder(recording, recAudio, 0);
        if (obs_output_start(recording)) return true;
        lastError = q(obs_output_get_last_error(recording));
        return false;
    }
    void stopRecording() { if (recording) obs_output_stop(recording); }
    void releaseRecording()
    {
        obs_output_release(recording);
        obs_encoder_release(recVideo);
        obs_encoder_release(recAudio);
        recording = nullptr;
        recVideo = recAudio = nullptr;
    }

    void shutdown()
    {
        stopStreams();
        stopRecording();
        // Warten, bis die Aufnahme sauber abgeschlossen ist.
        for (int i = 0; i < 300 && (streaming() || isRecording()); ++i) QThread::msleep(50);
        releaseStreams();
        releaseRecording();
        for (uint32_t ch = 0; ch < MAX_CHANNELS; ++ch) obs_set_output_source(ch, nullptr);
        audio.clear();
        obs_source_release(transition);
        transition = nullptr;
        for (auto &s : scenes) obs_scene_release(s.scene);
        scenes.clear();
        obs_shutdown();
    }
};
