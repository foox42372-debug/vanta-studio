// VANTA STUDIO - Oberflaeche (Qt 6)
#include <QtWidgets>
#include "engine.hpp"
#include <util/platform.h>

// ---- Live-Vorschau direkt aus libobs ----
class Preview : public QWidget {
public:
    Preview()
    {
        setAttribute(Qt::WA_NativeWindow);
        setAttribute(Qt::WA_PaintOnScreen);
        setAttribute(Qt::WA_NoSystemBackground);
        setMinimumSize(480, 270);
    }
    QPaintEngine *paintEngine() const override { return nullptr; }
    void destroy() { if (display) obs_display_destroy(display); display = nullptr; }
protected:
    void showEvent(QShowEvent *) override { create(); }
    void resizeEvent(QResizeEvent *) override
    {
        create();
        if (display) obs_display_resize(display, px(width()), px(height()));
    }
private:
    obs_display_t *display = nullptr;
    uint32_t px(int v) const { return uint32_t(qMax(1, int(v * devicePixelRatioF()))); }
    void create()
    {
        if (display || !isVisible()) return;
        gs_init_data gd{};
        gd.cx = px(width());
        gd.cy = px(height());
        gd.format = GS_BGRA;
        gd.zsformat = GS_ZS_NONE;
        gd.window.hwnd = reinterpret_cast<void *>(winId());
        display = obs_display_create(&gd, 0xFF0B0B0E);
        if (display) obs_display_add_draw_callback(display, draw, nullptr);
    }
    static void draw(void *, uint32_t cx, uint32_t cy)
    {
        obs_video_info v{};
        if (!obs_get_video_info(&v)) return;
        float scale = qMin(float(cx) / v.base_width, float(cy) / v.base_height);
        int w = int(v.base_width * scale), h = int(v.base_height * scale);
        gs_viewport_push();
        gs_projection_push();
        gs_ortho(0.0f, float(v.base_width), 0.0f, float(v.base_height), -100.0f, 100.0f);
        gs_set_viewport((int(cx) - w) / 2, (int(cy) - h) / 2, w, h);
        obs_render_main_texture();
        gs_projection_pop();
        gs_viewport_pop();
    }
};

// ---- Eigenschaften einer Quelle (Geraet, Fenster, Monitor, Datei ...) ----
static void editProperties(QWidget *parent, obs_source_t *src)
{
    obs_properties_t *props = obs_source_properties(src);
    if (!props) return;
    obs_data_t *settings = obs_source_get_settings(src);
    QDialog dlg(parent);
    dlg.setWindowTitle(q(obs_source_get_name(src)));
    dlg.setMinimumWidth(460);
    auto *form = new QFormLayout(&dlg);
    auto apply = [src, settings](obs_property_t *p) {
        obs_property_modified(p, settings);
        obs_source_update(src, settings);
    };
    for (obs_property_t *p = obs_properties_first(props); p; obs_property_next(&p)) {
        if (!obs_property_visible(p)) continue;
        const char *name = obs_property_name(p);
        QString label = q(obs_property_description(p));
        switch (obs_property_get_type(p)) {
        case OBS_PROPERTY_LIST: {
            auto *box = new QComboBox;
            bool isString = obs_property_list_format(p) == OBS_COMBO_FORMAT_STRING;
            bool isInt = obs_property_list_format(p) == OBS_COMBO_FORMAT_INT;
            if (!isString && !isInt) { delete box; break; }
            for (size_t i = 0; i < obs_property_list_item_count(p); ++i) {
                QVariant value = isString ? QVariant(q(obs_property_list_item_string(p, i)))
                                          : QVariant(qlonglong(obs_property_list_item_int(p, i)));
                box->addItem(q(obs_property_list_item_name(p, i)), value);
            }
            QVariant now = isString ? QVariant(q(obs_data_get_string(settings, name)))
                                    : QVariant(qlonglong(obs_data_get_int(settings, name)));
            box->setCurrentIndex(box->findData(now));
            QObject::connect(box, &QComboBox::activated, &dlg, [=](int i) {
                if (isString) obs_data_set_string(settings, name, u(box->itemData(i).toString()));
                else obs_data_set_int(settings, name, box->itemData(i).toLongLong());
                apply(p);
            });
            form->addRow(label, box);
            break;
        }
        case OBS_PROPERTY_BOOL: {
            auto *check = new QCheckBox(label);
            check->setChecked(obs_data_get_bool(settings, name));
            QObject::connect(check, &QCheckBox::toggled, &dlg, [=](bool on) {
                obs_data_set_bool(settings, name, on);
                apply(p);
            });
            form->addRow(check);
            break;
        }
        case OBS_PROPERTY_PATH: {
            auto *button = new QPushButton(q(obs_data_get_string(settings, name)));
            if (button->text().isEmpty()) button->setText("Datei waehlen ...");
            QObject::connect(button, &QPushButton::clicked, &dlg, [=, &dlg] {
                QString file = QFileDialog::getOpenFileName(&dlg, label);
                if (file.isEmpty()) return;
                button->setText(file);
                obs_data_set_string(settings, name, u(file));
                apply(p);
            });
            form->addRow(label, button);
            break;
        }
        default: break; // weitere Feldtypen behalten ihre Standardwerte
        }
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::accept);
    form->addRow(buttons);
    dlg.exec();
    obs_data_release(settings);
    obs_properties_destroy(props);
}

// Schlichte Liniensymbole fuer die Navigation (selbst gezeichnet).
static QIcon navIcon(int kind)
{
    QPixmap pm(40, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#b7a6ff"), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (kind) {
    case 0: for (int x : {7, 23}) for (int y : {7, 23}) p.drawRoundedRect(x, y, 10, 10, 2, 2); break;
    case 1: p.drawEllipse(6, 6, 28, 28); p.setBrush(QColor("#b7a6ff")); p.drawEllipse(15, 15, 10, 10); break;
    case 2: p.drawRect(6, 13, 22, 19); p.drawPolyline(QPolygon({{12, 8}, {34, 8}, {34, 26}})); break;
    case 3: p.drawRect(6, 9, 28, 22); p.drawLine(14, 20, 26, 20); p.drawLine(20, 14, 20, 26); break;
    case 4: for (int i = 0; i < 4; ++i) p.drawLine(9 + i * 7, 20 - (i % 2 ? 12 : 6), 9 + i * 7, 20 + (i % 2 ? 12 : 6)); break;
    case 5: p.drawEllipse(8, 8, 24, 24); p.setBrush(QColor("#e0556b")); p.setPen(Qt::NoPen); p.drawEllipse(13, 13, 14, 14); break;
    case 6: p.drawArc(6, 6, 28, 28, -45 * 16, 90 * 16); p.drawArc(6, 6, 28, 28, 135 * 16, 90 * 16); p.drawEllipse(17, 17, 6, 6); break;
    case 7: p.drawPolyline(QPolygon({{6, 30}, {15, 18}, {23, 24}, {34, 9}})); break;
    default: p.drawEllipse(13, 13, 14, 14); for (int a = 0; a < 8; ++a) { p.save(); p.translate(20, 20); p.rotate(a * 45); p.drawLine(0, -12, 0, -16); p.restore(); }
    }
    return QIcon(pm);
}

class MainWindow : public QMainWindow {
public:
    Engine &e;
    QSettings cfg;
    bool quiet = false;

    MainWindow(Engine &engine) : e(engine), cfg(engine.configDir + "/app.ini", QSettings::IniFormat)
    {
        setWindowTitle("VANTA STUDIO");
        resize(1500, 860);
        auto *central = new QWidget;
        auto *root = new QVBoxLayout(central);
        auto *top = new QHBoxLayout;
        nav = new QListWidget;
        nav->setObjectName("nav");
        nav->setFixedWidth(160);
        nav->setIconSize(QSize(20, 20));
        const char *titles[] = {"Dashboard", "Live-Studio", "Szenen", "Quellen", "Audio",
                                "Aufnahme", "Streaming", "Statistiken", "Einstellungen"};
        for (int i = 0; i < 9; ++i) new QListWidgetItem(navIcon(i), titles[i], nav);
        pages = new QStackedWidget;
        pages->setFixedWidth(330);
        e.fade = cfg.value("transition/fade", true).toBool();
        e.fadeMs = cfg.value("transition/ms", 300).toInt();
        for (QWidget *p : {dashboardPage(), livePage(), scenesPage(), sourcesPage(), audioPage(), recordPage(),
                           streamPage(), statsPage(), settingsPage()})
            pages->addWidget(p);
        auto *middle = new QVBoxLayout;
        sceneLabel = new QLabel;
        sceneLabel->setObjectName("title");
        preview = new Preview;
        middle->addWidget(sceneLabel);
        middle->addWidget(preview, 1);
        auto *mixerArea = new QScrollArea;
        mixerArea->setWidgetResizable(true);
        mixerArea->setFixedWidth(290);
        auto *mixer = new QWidget;
        mixerLayout = new QVBoxLayout(mixer);
        mixerArea->setWidget(mixer);
        top->addWidget(nav);
        top->addWidget(pages);
        top->addLayout(middle, 1);
        top->addWidget(mixerArea);
        root->addLayout(top, 1);
        auto *bottom = new QHBoxLayout;
        startStream = button("START STREAM", [this] { beginStream(); });
        stopStream = button("STOP STREAM", [this] { e.stopStreams(); });
        startRec = button("AUFNAHME STARTEN", [this] { beginRecording(); });
        stopRec = button("AUFNAHME STOPPEN", [this] { e.stopRecording(); });
        startStream->setObjectName("primary");
        for (auto *b : {startStream, stopStream, startRec, stopRec}) {
            b->setMinimumHeight(44);
            bottom->addWidget(b);
        }
        root->addLayout(bottom);
        setCentralWidget(central);
        connect(nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
        nav->setCurrentRow(0);
        connect(nav, &QListWidget::currentRowChanged, this, [this] {
            auto *effect = new QGraphicsOpacityEffect;
            QWidget *page = pages->currentWidget();
            page->setGraphicsEffect(effect);
            auto *anim = new QPropertyAnimation(effect, "opacity", effect);
            anim->setDuration(150);
            anim->setStartValue(0.0);
            anim->setEndValue(1.0);
            connect(anim, &QPropertyAnimation::finished, page, [page] { page->setGraphicsEffect(nullptr); });
            anim->start();
        });
        registerHotkeys();

        auto *meterTimer = new QTimer(this);
        connect(meterTimer, &QTimer::timeout, this, [this] {
            for (size_t i = 0; i < meters.size() && i < e.audio.size(); ++i)
                meters[i]->setValue(int(e.audio[i]->db.exchange(-60.0f)));
        });
        meterTimer->start(50);
        auto *statusTimer = new QTimer(this);
        connect(statusTimer, &QTimer::timeout, this, [this] { updateStatus(); });
        statusTimer->start(1000);
        auto *saveTimer = new QTimer(this);
        connect(saveTimer, &QTimer::timeout, this, [this] { e.save(); });
        saveTimer->start(10000);

        refreshAll();
        updateStatus();
    }

    ~MainWindow() override
    {
        unregisterHotkeys();
        os_cpu_usage_info_destroy(cpu);
    }

    void shutdown()
    {
        preview->destroy();
        e.save();
        e.shutdown();
    }

protected:
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override
    {
        MSG *msg = static_cast<MSG *>(message);
        if (msg->message == WM_HOTKEY) {
            runHotkey(int(msg->wParam));
            return true;
        }
        return QMainWindow::nativeEvent(type, message, result);
    }
    void closeEvent(QCloseEvent *ev) override
    {
        if (!quiet && (e.streaming() || e.isRecording()) &&
            QMessageBox::question(this, "VANTA STUDIO", "Stream/Aufnahme laeuft. Wirklich beenden?") != QMessageBox::Yes) {
            ev->ignore();
            return;
        }
        ev->accept();
    }

private:
    QListWidget *nav, *sceneList, *sourceList;
    QStackedWidget *pages;
    Preview *preview;
    QLabel *sceneLabel, *status, *space, *stats;
    QVBoxLayout *liveScenes;
    os_cpu_usage_info_t *cpu = nullptr;
    uint64_t lastBytes = 0;
    QVBoxLayout *mixerLayout;
    std::vector<QProgressBar *> meters;
    QPushButton *startStream, *stopStream, *startRec, *stopRec, *applyVideo;
    QLineEdit *keys[3], *customServer, *recDir;
    QCheckBox *enabled[3];
    QSpinBox *bitrate;
    QComboBox *resolution, *fps, *recFormat, *recQuality, *monitorDevice;

    template <typename F> QPushButton *button(const QString &text, F fn)
    {
        auto *b = new QPushButton(text);
        connect(b, &QPushButton::clicked, this, fn);
        return b;
    }
    static QVBoxLayout *page(QWidget *&w, const QString &title)
    {
        w = new QWidget;
        auto *l = new QVBoxLayout(w);
        auto *t = new QLabel(title);
        t->setObjectName("title");
        l->addWidget(t);
        return l;
    }
    static QString ask(QWidget *p, const QString &title, const QString &value = {})
    {
        bool ok = false;
        QString s = QInputDialog::getText(p, title, "Name:", QLineEdit::Normal, value, &ok);
        return ok ? s.trimmed() : QString();
    }

    QWidget *dashboardPage()
    {
        QWidget *w;
        auto *l = page(w, "Dashboard");
        status = new QLabel;
        status->setWordWrap(true);
        l->addWidget(status);
        l->addStretch();
        return w;
    }

    QWidget *livePage()
    {
        QWidget *w;
        auto *l = page(w, "Live-Studio");
        l->addWidget(new QLabel("Szene wechseln"));
        liveScenes = new QVBoxLayout;
        l->addLayout(liveScenes);
        l->addWidget(new QLabel("Uebergang"));
        auto *kind = new QComboBox;
        kind->addItems({"Schnitt", "Ueberblenden"});
        kind->setCurrentIndex(e.fade ? 1 : 0);
        auto *ms = new QSpinBox;
        ms->setRange(50, 3000);
        ms->setSuffix(" ms");
        ms->setValue(e.fadeMs);
        connect(kind, &QComboBox::activated, this, [this](int i) { e.fade = i == 1; cfg.setValue("transition/fade", e.fade); });
        connect(ms, &QSpinBox::valueChanged, this, [this](int v) { e.fadeMs = v; cfg.setValue("transition/ms", v); });
        l->addWidget(kind);
        l->addWidget(ms);
        l->addStretch();
        return w;
    }

    QWidget *statsPage()
    {
        QWidget *w;
        auto *l = page(w, "Statistiken");
        stats = new QLabel;
        stats->setWordWrap(true);
        l->addWidget(stats);
        l->addStretch();
        cpu = os_cpu_usage_info_start();
        return w;
    }

    void updateStats()
    {
        uint64_t bytes = 0;
        QStringList lines;
        for (auto &t : e.streams) bytes += obs_output_get_total_bytes(t.output);
        double kbit = bytes >= lastBytes ? (bytes - lastBytes) * 8.0 / 1000.0 : 0.0; // Takt: 1 s
        lastBytes = bytes;
        lines << QString("CPU-Last VANTA: %1 %").arg(os_cpu_usage_info_query(cpu), 0, 'f', 1);
        if (e.videoOk) {
            lines << QString("Bilder pro Sekunde: %1").arg(obs_get_active_fps(), 0, 'f', 1)
                  << QString("Renderzeit je Bild: %1 ms").arg(obs_get_average_frame_time_ns() / 1e6, 0, 'f', 2)
                  << QString("Verspaetete Bilder: %1 von %2").arg(obs_get_lagged_frames()).arg(obs_get_total_frames())
                  << QString("Vom Encoder ausgelassen: %1").arg(video_output_get_skipped_frames(obs_get_video()));
        }
        lines << QString("Upload gesamt: %1 kbit/s").arg(kbit, 0, 'f', 0);
        stats->setText(lines.join("\n\n"));
    }

    // ---- Globale Hotkeys (wirken auch, wenn ein Spiel im Vordergrund ist) ----
    static constexpr int HOTKEYS = 4;
    static const char *hotkeyName(int i)
    {
        static const char *n[HOTKEYS] = {"Stream starten/stoppen", "Aufnahme starten/stoppen",
                                         "Mikrofone stumm/an", "Naechste Szene"};
        return n[i];
    }
    void unregisterHotkeys()
    {
        for (int i = 0; i < HOTKEYS; ++i) UnregisterHotKey(HWND(winId()), i);
    }
    void registerHotkeys()
    {
        unregisterHotkeys();
        QStringList failed;
        for (int i = 0; i < HOTKEYS; ++i) {
            int code = cfg.value(QString("hotkey/%1").arg(i), 0).toInt(); // 0 = aus, 1..12 = Strg+F1..F12
            if (code >= 1 && code <= 12 &&
                !RegisterHotKey(HWND(winId()), i, MOD_CONTROL | MOD_NOREPEAT, VK_F1 + code - 1))
                failed << QString("Strg+F%1 (%2)").arg(code).arg(hotkeyName(i));
        }
        if (!failed.isEmpty() && !quiet)
            QMessageBox::warning(this, "Hotkeys", "Schon von einem anderen Programm belegt:\n" + failed.join('\n'));
    }
    void runHotkey(int id)
    {
        if (id == 0) {
            if (e.streaming()) e.stopStreams();
            else beginStream();
        } else if (id == 1) {
            if (e.isRecording()) e.stopRecording();
            else beginRecording();
        } else if (id == 2) {
            bool anyLive = false;
            for (auto &a : e.audio)
                if (QByteArray(obs_source_get_id(a->source)) == "wasapi_input_capture") anyLive |= !obs_source_muted(a->source);
            for (auto &a : e.audio)
                if (QByteArray(obs_source_get_id(a->source)) == "wasapi_input_capture") obs_source_set_muted(a->source, anyLive);
            refreshMixer();
        } else if (id == 3 && !e.scenes.empty()) {
            e.select((e.current + 1) % int(e.scenes.size()));
            refreshAll();
        }
    }

    QWidget *scenesPage()
    {
        QWidget *w;
        auto *l = page(w, "Szenen");
        sceneList = new QListWidget;
        l->addWidget(sceneList);
        connect(sceneList, &QListWidget::currentRowChanged, this, [this](int i) {
            e.select(i);
            refreshSources();
            for (int k = 0; k < liveScenes->count(); ++k)
                if (auto *b = qobject_cast<QPushButton *>(liveScenes->itemAt(k)->widget())) b->setChecked(k == i);
        });
        l->addWidget(button("Neue Szene", [this] {
            QString n = ask(this, "Neue Szene");
            if (!n.isEmpty()) { e.addScene(n); refreshAll(); }
        }));
        l->addWidget(button("Umbenennen", [this] {
            QString n = ask(this, "Szene umbenennen", e.sceneName(e.current));
            if (n.isEmpty() || Engine::nameTaken(n)) return;
            obs_source_set_name(obs_scene_get_source(e.scene()), u(n));
            refreshAll();
        }));
        l->addWidget(button("Loeschen", [this] { e.removeScene(e.current); refreshAll(); }));
        return w;
    }

    obs_sceneitem_t *selectedItem()
    {
        auto list = Engine::items(e.scene());
        int row = sourceList->currentRow();
        if (row < 0 || row >= int(list.size())) return nullptr;
        return list[list.size() - 1 - row];
    }

    QWidget *sourcesPage()
    {
        QWidget *w;
        auto *l = page(w, "Quellen");
        sourceList = new QListWidget;
        l->addWidget(sourceList);
        connect(sourceList, &QListWidget::itemChanged, this, [this](QListWidgetItem *li) {
            auto list = Engine::items(e.scene());
            int row = sourceList->row(li);
            if (row >= 0 && row < int(list.size()))
                obs_sceneitem_set_visible(list[list.size() - 1 - row], li->checkState() == Qt::Checked);
        });
        auto *add = new QPushButton("Quelle hinzufuegen");
        auto *menu = new QMenu(add);
        const std::pair<const char *, const char *> types[] = {
            {"monitor_capture", "Bildschirmaufnahme"}, {"window_capture", "Fensteraufnahme"},
            {"game_capture", "Game Capture"},          {"dshow_input", "Webcam"},
            {"image_source", "Bild"},                  {"ffmpeg_source", "Mediendatei"}};
        for (auto &t : types)
            menu->addAction(t.second, this, [this, t] {
                if (auto *item = e.addSource(t.first, t.second)) {
                    refreshAll();
                    editProperties(this, obs_sceneitem_get_source(item));
                } else {
                    QMessageBox::warning(this, "VANTA STUDIO", "Diese Quelle ist auf diesem PC nicht verfuegbar.");
                }
            });
        add->setMenu(menu);
        l->addWidget(add);
        l->addWidget(button("Eigenschaften", [this] {
            if (auto *i = selectedItem()) editProperties(this, obs_sceneitem_get_source(i));
        }));
        l->addWidget(button("Position und Groesse", [this] { transform(); }));
        auto move = [this](obs_order_movement m, int delta) {
            int row = sourceList->currentRow();
            if (auto *i = selectedItem()) {
                obs_sceneitem_set_order(i, m);
                refreshSources();
                sourceList->setCurrentRow(qBound(0, row + delta, sourceList->count() - 1));
            }
        };
        l->addWidget(button("Nach oben", [move] { move(OBS_ORDER_MOVE_UP, -1); }));
        l->addWidget(button("Nach unten", [move] { move(OBS_ORDER_MOVE_DOWN, 1); }));
        l->addWidget(button("Entfernen", [this] {
            if (auto *i = selectedItem()) { e.removeItem(i); refreshAll(); }
        }));
        return w;
    }

    void transform()
    {
        obs_sceneitem_t *item = selectedItem();
        if (!item) return;
        vec2 pos, size;
        obs_sceneitem_get_pos(item, &pos);
        obs_sceneitem_get_bounds(item, &size);
        QDialog d(this);
        d.setWindowTitle("Position und Groesse");
        auto *f = new QFormLayout(&d);
        QSpinBox *s[4];
        const char *names[4] = {"X", "Y", "Breite", "Hoehe"};
        float values[4] = {pos.x, pos.y, size.x, size.y};
        for (int i = 0; i < 4; ++i) {
            s[i] = new QSpinBox;
            s[i]->setRange(i < 2 ? -8000 : 1, 8000);
            s[i]->setValue(int(values[i]));
            f->addRow(names[i], s[i]);
        }
        for (auto *box : s)
            connect(box, &QSpinBox::valueChanged, &d, [item, s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3]] {
                Engine::place(item, s0->value(), s1->value(), s2->value(), s3->value());
            });
        d.exec();
    }

    QWidget *audioPage()
    {
        QWidget *w;
        auto *l = page(w, "Audio Mixer");
        l->addWidget(button("Mikrofon hinzufuegen", [this] { addDevice("wasapi_input_capture", "Mikrofon"); }));
        l->addWidget(button("Desktop-Audio hinzufuegen", [this] { addDevice("wasapi_output_capture", "Desktop-Audio"); }));
        auto *hint = new QLabel("Mikrofon-Test: beim Mikrofon \"Mithoeren\" aktivieren. Kopfhoerer verwenden, sonst Rueckkopplung.");
        hint->setWordWrap(true);
        l->addWidget(hint);
        l->addWidget(new QLabel("Geraet zum Mithoeren:"));
        monitorDevice = new QComboBox;
        monitorDevice->addItem("Standard", "default");
        obs_enum_audio_monitoring_devices([](void *p, const char *name, const char *id) {
            static_cast<QComboBox *>(p)->addItem(q(name), q(id));
            return true;
        }, monitorDevice);
        monitorDevice->setCurrentIndex(qMax(0, monitorDevice->findData(cfg.value("monitor", "default"))));
        auto setMonitor = [this] {
            obs_set_audio_monitoring_device(u(monitorDevice->currentText()), u(monitorDevice->currentData().toString()));
            cfg.setValue("monitor", monitorDevice->currentData());
        };
        setMonitor();
        connect(monitorDevice, &QComboBox::activated, this, setMonitor);
        l->addWidget(monitorDevice);
        l->addStretch();
        return w;
    }

    void addDevice(const char *id, const QString &label)
    {
        if (AudioEntry *a = e.addDevice(id, label)) {
            refreshMixer();
            editProperties(this, a->source);
        }
    }

    QWidget *streamPage()
    {
        QWidget *w;
        auto *l = page(w, "Streaming");
        const char *names[3] = {"Twitch", "YouTube", "Eigener RTMP-Server"};
        for (int i = 0; i < 3; ++i) {
            enabled[i] = new QCheckBox(names[i]);
            enabled[i]->setChecked(cfg.value(QString("stream/on%1").arg(i)).toBool());
            keys[i] = new QLineEdit;
            keys[i]->setEchoMode(QLineEdit::Password);
            keys[i]->setPlaceholderText("Stream-Key");
            QByteArray stored = QByteArray::fromBase64(cfg.value(QString("stream/key%1").arg(i)).toByteArray());
            keys[i]->setText(QString::fromUtf8(dpapi(stored, false)));
            l->addWidget(enabled[i]);
            if (i == 2) {
                customServer = new QLineEdit(cfg.value("stream/server").toString());
                customServer->setPlaceholderText("rtmp://server/app");
                l->addWidget(customServer);
            }
            l->addWidget(keys[i]);
        }
        bitrate = new QSpinBox;
        bitrate->setRange(500, 20000);
        bitrate->setSuffix(" kbit/s");
        bitrate->setValue(cfg.value("stream/bitrate", 6000).toInt());
        l->addWidget(new QLabel("Video-Bitrate"));
        l->addWidget(bitrate);
        auto *hint = new QLabel("Keys werden mit Windows DPAPI verschluesselt gespeichert.\n"
                                "Kontoanmeldung, Titel und Kategorie: in dieser Version nicht verfuegbar.");
        hint->setWordWrap(true);
        l->addWidget(hint);
        l->addStretch();
        return w;
    }

    void storeStreamSettings()
    {
        for (int i = 0; i < 3; ++i) {
            cfg.setValue(QString("stream/on%1").arg(i), enabled[i]->isChecked());
            cfg.setValue(QString("stream/key%1").arg(i), dpapi(keys[i]->text().trimmed().toUtf8(), true).toBase64());
        }
        cfg.setValue("stream/server", customServer->text().trimmed());
        cfg.setValue("stream/bitrate", bitrate->value());
    }

    void beginStream()
    {
        storeStreamSettings();
        const QString servers[3] = {"rtmp://live.twitch.tv/app", "rtmps://a.rtmps.youtube.com:443/live2",
                                    customServer->text().trimmed()};
        const QString names[3] = {"Twitch", "YouTube", "RTMP"};
        std::vector<StreamTarget> targets;
        QStringList problems;
        for (int i = 0; i < 3; ++i) {
            if (!enabled[i]->isChecked()) continue;
            QString key = keys[i]->text().trimmed();
            if (key.isEmpty()) problems << names[i] + ": Stream-Key fehlt.";
            else if (!vanta::validRtmpUrl(servers[i].toStdString())) problems << names[i] + ": Serveradresse ungueltig.";
            else {
                QMutexLocker lock(&Log::mutex);
                Log::secrets << key;
                targets.push_back({names[i], servers[i], key});
            }
        }
        if (targets.empty() && problems.isEmpty()) problems << "Unter \"Streaming\" mindestens ein Ziel aktivieren.";
        if (problems.isEmpty()) e.startStreams(targets, bitrate->value(), problems);
        if (!problems.isEmpty()) QMessageBox::warning(this, "Stream", problems.join('\n'));
        updateStatus();
    }

    QWidget *recordPage()
    {
        QWidget *w;
        auto *l = page(w, "Aufnahmen");
        recDir = new QLineEdit(cfg.value("rec/dir", QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).toString());
        recDir->setReadOnly(true);
        l->addWidget(new QLabel("Speicherort"));
        l->addWidget(recDir);
        l->addWidget(button("Ordner waehlen", [this] {
            QString d = QFileDialog::getExistingDirectory(this, "Speicherort", recDir->text());
            if (!d.isEmpty()) { recDir->setText(d); cfg.setValue("rec/dir", d); updateStatus(); }
        }));
        recFormat = new QComboBox;
        recFormat->addItems({"mkv", "mp4"});
        recFormat->setCurrentText(cfg.value("rec/format", "mkv").toString());
        recQuality = new QComboBox;
        recQuality->addItem("Hoch", 18);
        recQuality->addItem("Mittel", 23);
        recQuality->addItem("Kleine Datei", 28);
        recQuality->setCurrentIndex(cfg.value("rec/quality", 1).toInt());
        l->addWidget(new QLabel("Format (mkv uebersteht auch einen Absturz)"));
        l->addWidget(recFormat);
        l->addWidget(new QLabel("Qualitaet"));
        l->addWidget(recQuality);
        space = new QLabel;
        l->addWidget(space);
        l->addStretch();
        return w;
    }

    void beginRecording()
    {
        cfg.setValue("rec/format", recFormat->currentText());
        cfg.setValue("rec/quality", recQuality->currentIndex());
        QString path = recDir->text() + "/VANTA " +
                       QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss-zzz") + "." + recFormat->currentText();
        if (!e.startRecording(path, recQuality->currentData().toInt()))
            QMessageBox::warning(this, "Aufnahme", "Aufnahme konnte nicht gestartet werden.\n" + e.lastError);
        updateStatus();
    }

    QWidget *settingsPage()
    {
        QWidget *w;
        auto *l = page(w, "Einstellungen");
        resolution = new QComboBox;
        for (const char *r : {"1920x1080", "1280x720", "2560x1440"}) resolution->addItem(r);
        resolution->setCurrentText(cfg.value("video/resolution", "1920x1080").toString());
        fps = new QComboBox;
        fps->addItems({"30", "60"});
        fps->setCurrentText(cfg.value("video/fps", "30").toString());
        l->addWidget(new QLabel("Aufloesung"));
        l->addWidget(resolution);
        l->addWidget(new QLabel("Bilder pro Sekunde"));
        l->addWidget(fps);
        applyVideo = button("Uebernehmen (nach Neustart)", [this] {
            cfg.setValue("video/resolution", resolution->currentText());
            cfg.setValue("video/fps", fps->currentText());
            QMessageBox::information(this, "VANTA STUDIO", "Gespeichert. Bitte VANTA STUDIO neu starten.");
        });
        l->addWidget(applyVideo);
        l->addWidget(new QLabel("Globale Hotkeys"));
        for (int i = 0; i < HOTKEYS; ++i) {
            auto *box = new QComboBox;
            box->addItem("Aus");
            for (int f = 1; f <= 12; ++f) box->addItem(QString("Strg+F%1").arg(f));
            box->setCurrentIndex(cfg.value(QString("hotkey/%1").arg(i), 0).toInt());
            connect(box, &QComboBox::activated, this, [this, i](int code) {
                cfg.setValue(QString("hotkey/%1").arg(i), code);
                registerHotkeys();
            });
            l->addWidget(new QLabel(hotkeyName(i)));
            l->addWidget(box);
        }
        l->addWidget(button("Log-Ordner oeffnen", [this] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(e.configDir));
        }));
        auto *lic = new QLabel("VANTA STUDIO ist freie Software (GPL-2.0-or-later) und nutzt libobs (OBS Project) und Qt.");
        lic->setWordWrap(true);
        l->addWidget(lic);
        l->addStretch();
        return w;
    }

    void refreshAll()
    {
        QSignalBlocker block(sceneList);
        sceneList->clear();
        for (int i = 0; i < int(e.scenes.size()); ++i) sceneList->addItem(e.sceneName(i));
        sceneList->setCurrentRow(e.current);
        refreshSources();
        refreshMixer();
        while (QLayoutItem *item = liveScenes->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        for (int i = 0; i < int(e.scenes.size()); ++i) {
            auto *b = button(e.sceneName(i), [this, i] { sceneList->setCurrentRow(i); refreshAll(); });
            b->setCheckable(true);
            b->setChecked(i == e.current);
            liveScenes->addWidget(b);
        }
    }

    void refreshSources()
    {
        sceneLabel->setText(e.scenes.empty() ? QString() : e.sceneName(e.current));
        QSignalBlocker block(sourceList);
        sourceList->clear();
        auto list = Engine::items(e.scene());
        for (auto it = list.rbegin(); it != list.rend(); ++it) {
            auto *li = new QListWidgetItem(q(obs_source_get_name(obs_sceneitem_get_source(*it))), sourceList);
            li->setCheckState(obs_sceneitem_visible(*it) ? Qt::Checked : Qt::Unchecked);
        }
    }

    void refreshMixer()
    {
        meters.clear();
        while (QLayoutItem *item = mixerLayout->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        for (size_t i = 0; i < e.audio.size(); ++i) {
            AudioEntry *a = e.audio[i].get();
            auto *box = new QGroupBox(q(obs_source_get_name(a->source)));
            auto *l = new QVBoxLayout(box);
            auto *meter = new QProgressBar;
            meter->setRange(-60, 0);
            meter->setValue(-60);
            meter->setTextVisible(false);
            meter->setFixedHeight(8);
            meters.push_back(meter);
            auto *row = new QHBoxLayout;
            auto *slider = new QSlider(Qt::Horizontal);
            slider->setRange(0, 100);
            slider->setValue(a->percent);
            auto *value = new QLabel(QString("%1 %").arg(a->percent));
            row->addWidget(slider);
            row->addWidget(value);
            auto *mute = new QPushButton("Mute");
            mute->setCheckable(true);
            mute->setChecked(obs_source_muted(a->source));
            auto *monitor = new QCheckBox("Mithoeren");
            monitor->setChecked(obs_source_get_monitoring_type(a->source) != OBS_MONITORING_TYPE_NONE);
            l->addWidget(meter);
            l->addLayout(row);
            l->addWidget(mute);
            l->addWidget(monitor);
            connect(slider, &QSlider::valueChanged, this, [a, value](int v) {
                a->setVolume(v);
                value->setText(QString("%1 %").arg(v));
            });
            connect(mute, &QPushButton::toggled, this, [a](bool m) { obs_source_set_muted(a->source, m); });
            connect(monitor, &QCheckBox::toggled, this, [a](bool on) {
                obs_source_set_monitoring_type(a->source,
                    on ? OBS_MONITORING_TYPE_MONITOR_AND_OUTPUT : OBS_MONITORING_TYPE_NONE);
            });
            if (e.isGlobal(a->source)) {
                if (QByteArray(obs_source_get_id(a->source)) == "wasapi_input_capture") {
                    auto *ns = new QCheckBox("Rauschunterdrueckung");
                    ns->setChecked(a->noiseSuppression());
                    connect(ns, &QCheckBox::toggled, this, [a](bool on) { a->setNoiseSuppression(on); });
                    l->addWidget(ns);
                }
                l->addWidget(button("Geraet waehlen", [this, a] { editProperties(this, a->source); }));
                l->addWidget(button("Entfernen", [this, i] {
                    meters.clear();
                    e.removeDevice(i);
                    QTimer::singleShot(0, this, [this] { refreshMixer(); });
                }));
            }
            mixerLayout->addWidget(box);
        }
        mixerLayout->addStretch();
    }

    void updateStatus()
    {
        updateStats();
        QStringList lines;
        lines << (e.videoOk ? "Video: bereit" : "Video: nicht verfuegbar");
        for (auto &t : e.streams) {
            QString s = "getrennt";
            if (obs_output_reconnecting(t.output)) s = "verbindet neu ...";
            else if (obs_output_active(t.output))
                s = QString("live, %1 MB gesendet, %2 Frames verworfen")
                        .arg(obs_output_get_total_bytes(t.output) / 1000000)
                        .arg(obs_output_get_frames_dropped(t.output));
            else if (const char *err = obs_output_get_last_error(t.output)) s = "Fehler: " + q(err);
            else if (obs_output_get_total_bytes(t.output) == 0) s = "nicht verbunden (Key, Server und Internet pruefen)";
            lines << t.name + ": " + s;
        }
        lines << (e.isRecording() ? "Aufnahme laeuft" : "Keine Aufnahme");
        status->setText(lines.join("\n\n"));
        QStorageInfo disk(recDir->text());
        space->setText(QString("Freier Speicher: %1 GB").arg(disk.bytesAvailable() / 1e9, 0, 'f', 1));
        startStream->setEnabled(e.videoOk && !e.streaming());
        stopStream->setEnabled(e.streaming());
        startRec->setEnabled(e.videoOk && !e.isRecording());
        stopRec->setEnabled(e.isRecording());
    }
};

static const char *STYLE = R"(
* { color:#e8e8ee; font-family:'Segoe UI'; font-size:13px; }
QMainWindow, QDialog, QWidget { background:#121216; }
QListWidget, QScrollArea, QLineEdit, QSpinBox, QComboBox, QMenu { background:#1a1a20; border:1px solid #2a2a33; border-radius:6px; padding:4px; }
QListWidget::item { padding:8px; border-radius:4px; }
QListWidget::item:selected, QMenu::item:selected { background:#3b2d63; }
QPushButton { background:#24242c; border:1px solid #32323d; border-radius:6px; padding:8px 12px; }
QPushButton:hover { border-color:#7c5cff; }
QPushButton:checked { background:#3b2d63; border-color:#7c5cff; }
QPushButton#primary { background:#6a48e8; font-weight:600; }
QPushButton:disabled, QPushButton#primary:disabled { background:#1a1a20; color:#666; }
QLabel#title { font-size:17px; font-weight:600; }
QGroupBox { border:1px solid #2a2a33; border-radius:6px; margin-top:12px; padding-top:8px; }
QGroupBox::title { subcontrol-origin:margin; left:8px; }
QProgressBar { background:#24242c; border:none; }
QProgressBar::chunk { background:#7c5cff; }
)";

int main(int argc, char **argv)
{
    // libobs erwartet seine Daten relativ zu bin/64bit.
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    QString exeDir = QFileInfo(QString::fromWCharArray(exe)).absolutePath();
    SetCurrentDirectoryW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(exeDir).utf16()));

    QApplication app(argc, argv);
    app.setApplicationName("VANTA STUDIO");
    app.setStyleSheet(STYLE);
    app.setWindowIcon(QIcon(":/logo.png"));
    app.setApplicationVersion(VANTA_VERSION);
    const bool selftest = app.arguments().contains("--selftest");
    const QString dir = selftest ? QDir::tempPath() + "/vanta-selftest"
                                 : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (selftest) QDir(dir).removeRecursively();

    QLockFile lock(QDir::tempPath() + "/vanta-studio.lock");
    if (!selftest && !lock.tryLock()) {
        QMessageBox::information(nullptr, "VANTA STUDIO", "VANTA STUDIO laeuft bereits.");
        return 0;
    }

    QStringList report;
    auto finish = [&](int code) {
        QFile f("selftest.txt");
        if (selftest) {
            f.setFileName(QDir::tempPath() + "/vanta-selftest.txt");
            if (f.open(QIODevice::WriteOnly)) f.write(report.join('\n').toUtf8() + "\n");
        }
        return code;
    };

    QSplashScreen splash(QPixmap(":/logo.png").scaled(280, 280, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    if (!selftest) {
        splash.show();
        splash.showMessage("VANTA STUDIO " VANTA_VERSION " wird geladen ...", Qt::AlignBottom | Qt::AlignHCenter, QColor("#e8e8ee"));
        app.processEvents();
    }
    Engine engine;
    if (!engine.start(dir)) {
        report << "FEHLER: " + engine.lastError;
        if (!selftest) QMessageBox::critical(nullptr, "VANTA STUDIO", engine.lastError);
        return finish(1);
    }
    QSettings cfg(dir + "/app.ini", QSettings::IniFormat);
    QStringList res = cfg.value("video/resolution", "1920x1080").toString().split('x');
    engine.resetVideo(res.value(0).toInt(), res.value(1).toInt(), cfg.value("video/fps", 30).toInt());
    QStringList failed = engine.loadModules();
    engine.load();
    report << QString("Video: %1").arg(engine.videoOk ? "OK" : "NICHT VERFUEGBAR - " + engine.lastError)
           << "Nicht geladene Module: " + (failed.isEmpty() ? QString("keine") : failed.join(", "))
           << QString("Szenen: %1, Audioquellen: %2").arg(engine.scenes.size()).arg(engine.audio.size());

    MainWindow window(engine);
    window.quiet = selftest;
    if (!selftest) {
        window.show();
        splash.finish(&window);
        if (!engine.videoOk) QMessageBox::critical(&window, "VANTA STUDIO", engine.lastError);
        if (!failed.isEmpty())
            QMessageBox::warning(&window, "VANTA STUDIO", "Nicht verfuegbare Module: " + failed.join(", "));
        int code = app.exec();
        window.shutdown();
        return code;
    }

    // Selbsttest: Szenen, Audio-Aufraeumen, Aufnahme (MP4/MKV), Streaming an zwei lokale RTMP-Server.
    int code = 0;
    auto check = [&](bool ok, const QString &what) {
        report << (ok ? "OK     " : "FEHLER ") + what;
        if (!ok) code = 1;
    };
    window.show();
    check(failed.isEmpty(), "alle Module geladen");
    check(engine.videoOk, "Video gestartet");
    check(engine.transition != nullptr, "Uebergang erzeugt");

    const size_t scenesBefore = engine.scenes.size(), audioBefore = engine.audio.size();
    engine.addScene("Testszene");
    check(engine.addSource("ffmpeg_source", "Testmedium") != nullptr, "Medienquelle angelegt");
    check(engine.audio.size() == audioBefore + 1, "Medienquelle erscheint im Mixer");
    engine.removeScene(engine.current);
    check(engine.scenes.size() == scenesBefore && engine.audio.size() == audioBefore, "Szene loeschen raeumt Mixer auf");
    engine.addScene("Bleibt");
    engine.save();
    QFile saved(dir + "/scenes.json");
    check(saved.open(QIODevice::ReadOnly) && saved.readAll().contains("Bleibt"), "Szenen gespeichert");

    auto wait = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    for (const char *ext : {"mp4", "mkv"}) {
        const QString file = QDir::tempPath() + "/vanta-test." + ext;
        QFile::remove(file);
        check(engine.startRecording(file, 23), QString("Aufnahme %1 gestartet").arg(ext));
        wait(4000);
        engine.stopRecording();
        for (int i = 0; i < 100 && engine.isRecording(); ++i) wait(50);
        check(!engine.isRecording() && QFileInfo(file).size() > 1000, QString("Aufnahme %1 geschrieben").arg(ext));
    }

    const int at = app.arguments().indexOf("--stream");
    if (at > 0 && at + 2 < app.arguments().size()) {
        const QString key = "geheim-testkey";
        { QMutexLocker l(&Log::mutex); Log::secrets << key; }
        QStringList errors;
        check(engine.startStreams({{"A", app.arguments()[at + 1], key}, {"B", app.arguments()[at + 2], key}}, 1500, errors),
              "Streaming gestartet " + errors.join(' '));
        wait(8000);
        for (auto &t : engine.streams)
            check(obs_output_active(t.output) && obs_output_get_total_bytes(t.output) > 1000, "Ziel " + t.name + " sendet Daten");
        engine.stopStreams();
        for (int i = 0; i < 100 && engine.streaming(); ++i) wait(50);
        QFile log(dir + "/vanta.log");
        check(log.open(QIODevice::ReadOnly) && !log.readAll().contains(key.toUtf8()), "Stream-Key nicht im Log");
    }

    // Bildschirmfotos der Oberflaeche (die Vorschauflaeche selbst wird dabei nicht erfasst).
    auto *nav = window.findChild<QListWidget *>("nav");
    for (int i = 0; nav && i < nav->count(); ++i) {
        nav->setCurrentRow(i);
        wait(300);
        window.grab().save(QDir::tempPath() + QString("/vanta-ui-%1.png").arg(i));
    }
    check(nav && nav->count() == 9, "neun Menues vorhanden");
    window.shutdown();
    report << (code ? "ERGEBNIS: FEHLER" : "ERGEBNIS: OK");
    return finish(code);
}
