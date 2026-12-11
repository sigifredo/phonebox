

// own
#include <AppCatalog.hpp>
#include <AudioControl.hpp>
#include <BatteryList.hpp>
#include <ClipboardHistory.hpp>
#include <ConfigStore.hpp>
#include <MediaControl.hpp>
#include <Mpris.hpp>
#include <PcApi.hpp>
#include <ProcessList.hpp>

// qt
#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxPc : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    /// @brief Una configuración con una sola página con los widgets de @p types.
    QString configWith(const QStringList &types, const QJsonObject &options = {})
    {
        QJsonArray widgets;
        int y = 0;

        for (const QString &type : types)
            widgets.append(QJsonObject{{"id", type}, {"type", type}, {"x", 0}, {"y", y++}, {"w", 4}, {"h", 2}, {"options", options}});

        const QString path = dir_.path() + QStringLiteral("/config-%1.json").arg(types.join('-'));
        QFile file(path);

        file.open(QIODevice::WriteOnly);
        file.write(QJsonDocument(QJsonObject{{"pages", QJsonArray{QJsonObject{{"id", "p"}, {"title", "P"}, {"icon", "P"}, {"widgets", widgets}}}}}).toJson());

        return path;
    }

    static HttpRequest request(const QString &method, const QString &path, const QString &query = {})
    {
        HttpRequest out;

        out.method = method;
        out.path = path;
        out.query = QUrlQuery(query);

        return out;
    }

private slots:
    void launcherProgramsAreNamedAfterTheirProcess()
    {
        QCOMPARE(AppCatalog::programOf("/usr/bin/firefox %u"), QStringLiteral("firefox"));
        QCOMPARE(AppCatalog::programOf("env VAR=1 firefox"), QString());
        QCOMPARE(AppCatalog::programOf("\"/opt/app/bin/app\" --x"), QStringLiteral("app"));
        QCOMPARE(AppCatalog::programOf("sh -c foo"), QString());
        QCOMPARE(AppCatalog::programOf(""), QString());
    }

    void wpctlVolumeIsParsed()
    {
        const auto level = AudioControl::parseWpctl(QStringLiteral("Volume: 0.45\n"));

        QVERIFY(level);
        QCOMPARE(level->volume, 45);
        QVERIFY(!level->muted);
        QVERIFY(AudioControl::parseWpctl(QStringLiteral("Volume: 0.30 [MUTED]"))->muted);
        QVERIFY(!AudioControl::parseWpctl(QStringLiteral("no hay nada")));
    }

    void pactlVolumeIsParsed()
    {
        const auto level = AudioControl::parsePactl(QStringLiteral("Volume: front-left: 29491 /  45% / -20.87 dB,   front-right: 29491 /  45% / -20.87 dB"), QStringLiteral("Mute: yes"));

        QVERIFY(level);
        QCOMPARE(level->volume, 45);
        QVERIFY(level->muted);
        QVERIFY(!AudioControl::parsePactl(QStringLiteral("x"), QStringLiteral("Mute: no")));
    }

    void mprisPropertiesBecomeASnapshot()
    {
        const QVariantMap metadata{{"xesam:title", "Canción"}, {"xesam:artist", QStringList{"Artista", "Otro"}}, {"xesam:album", "Álbum"}, {"mpris:length", qlonglong(200000000)}, {"mpris:artUrl", "file:///tmp/a.png"}};
        const QVariantMap properties{{"PlaybackStatus", "Playing"}, {"Metadata", metadata}, {"Position", qlonglong(30000000)}, {"CanSeek", true}};
        const auto media = Mpris::fromProperties("org.mpris.MediaPlayer2.brave.instance4175", properties);

        QVERIFY(media);
        QCOMPARE(media->app, QStringLiteral("brave"));
        QCOMPARE(media->player, QStringLiteral("brave.instance4175"));
        QVERIFY(media->playing);
        QCOMPARE(media->title, QStringLiteral("Canción"));
        QCOMPARE(media->artist, QStringLiteral("Artista, Otro"));
        QCOMPARE(media->posMs, 30000);
        QCOMPARE(media->durMs, 200000);
        QVERIFY(media->canSeek);
        QCOMPARE(media->artUrl, QStringLiteral("file:///tmp/a.png"));
        // Un reproductor parado y sin pista no es «algo suena».
        QVERIFY(!Mpris::fromProperties("org.mpris.MediaPlayer2.vlc", QVariantMap{{"PlaybackStatus", "Stopped"}, {"Metadata", QVariantMap{}}}));
        QVERIFY(!Mpris::fromProperties("org.mpris.MediaPlayer2.vlc", QVariantMap{}));
        // Sin duración no se puede saltar; un artista suelto (texto) también vale.
        const auto live = Mpris::fromProperties("org.mpris.MediaPlayer2.radio", QVariantMap{{"PlaybackStatus", "Paused"}, {"Metadata", QVariantMap{{"xesam:title", "En vivo"}, {"xesam:artist", "Radio"}}}});

        QVERIFY(live);
        QVERIFY(!live->playing);
        QVERIFY(!live->canSeek);
        QCOMPARE(live->artist, QStringLiteral("Radio"));
    }

    void mprisChoosesWhatToShow()
    {
        const auto candidate = [](const QString &service, bool playing)
        {
            MediaControl::Snapshot media;

            media.title = "x";
            media.playing = playing;

            return Mpris::Candidate{media, "org.mpris.MediaPlayer2." + service};
        };

        QVERIFY(!Mpris::best({}, {}));

        // El que suena gana; el espejo de Plasma pierde ante el navegador aunque los dos suenen.
        const QList<Mpris::Candidate> list{candidate("brave.instance1", true), candidate("plasma-browser-integration", true), candidate("vlc", false)};

        QCOMPARE(Mpris::best(list, {})->service, QStringLiteral("org.mpris.MediaPlayer2.brave.instance1"));
        QCOMPARE(Mpris::best({candidate("plasma-browser-integration", true), candidate("brave.instance1", true)}, {})->service, QStringLiteral("org.mpris.MediaPlayer2.brave.instance1"));
        QCOMPARE(Mpris::best({candidate("vlc", false), candidate("spotify", true)}, {})->service, QStringLiteral("org.mpris.MediaPlayer2.spotify"));
        // El elegido manda, y si ya no está se vuelve al que suena.
        QCOMPARE(Mpris::best(list, "org.mpris.MediaPlayer2.vlc")->service, QStringLiteral("org.mpris.MediaPlayer2.vlc"));
        QCOMPARE(Mpris::best(list, "org.mpris.MediaPlayer2.cerrado")->service, QStringLiteral("org.mpris.MediaPlayer2.brave.instance1"));
        // Nada suena: el primero con pista.
        QCOMPARE(Mpris::best({candidate("vlc", false), candidate("mpv", false)}, {})->service, QStringLiteral("org.mpris.MediaPlayer2.vlc"));
        QCOMPARE(Mpris::shortName("org.mpris.MediaPlayer2.firefox.instance_1_23"), QStringLiteral("firefox"));
        QCOMPARE(Mpris::shortName("org.mpris.MediaPlayer2.brave.instance4175"), QStringLiteral("brave"));
    }

    void desktopEntriesAreParsed()
    {
        const QString text = "[Desktop Entry]\nType=Application\nName=Editor\nName[es]=Editor de texto\nIcon=text-editor\n\n[Desktop Action new]\nName=Nuevo\n";
        const AppCatalog::App es = AppCatalog::parseDesktop("/usr/share/applications/editor.desktop", text, "es");
        const AppCatalog::App en = AppCatalog::parseDesktop("/usr/share/applications/editor.desktop", text, "en");

        QCOMPARE(es.name, QStringLiteral("Editor de texto"));
        QCOMPARE(en.name, QStringLiteral("Editor"));
        QCOMPARE(es.icon, QStringLiteral("text-editor"));
        QCOMPARE(es.id.size(), 16);
        QVERIFY(!es.id.contains('/'));
        QVERIFY(AppCatalog::parseDesktop("/a.desktop", "[Desktop Entry]\nType=Application\nName=Oculta\nNoDisplay=true\n", "en").name.isEmpty());
        QVERIFY(AppCatalog::parseDesktop("/a.desktop", "[Desktop Entry]\nType=Link\nName=Enlace\n", "en").name.isEmpty());
    }

    void clipboardHistoryKeepsTheLastTexts()
    {
        QList<ClipboardHistory::Item> items;

        items = ClipboardHistory::add(items, "uno", 1, 10);
        items = ClipboardHistory::add(items, "dos", 2, 20);
        items = ClipboardHistory::add(items, "uno", 3, 30);

        QCOMPARE(items.size(), 2);
        QCOMPARE(items[0].text, QStringLiteral("uno"));
        QCOMPARE(items[0].id, 3);
        QCOMPARE(ClipboardHistory::add(items, "   ", 4, 40).size(), 2);
        QCOMPARE(ClipboardHistory::add(items, QString(ClipboardHistory::MaxChars + 1, 'x'), 4, 40).size(), 2);

        for (int i = 0; i < 20; ++i)
            items = ClipboardHistory::add(items, QString::number(i), 10 + i, i);

        QCOMPARE(items.size(), ClipboardHistory::MaxItems);
    }

    void clipboardIsRecordedOnlyWhenAWidgetAllowsIt()
    {
        bool recording = false;
        ClipboardHistory history([&recording] { return recording; });

        QGuiApplication::clipboard()->setText("sin permiso");
        QTRY_COMPARE_WITH_TIMEOUT(history.snapshot().size(), 0, 300);

        recording = true;
        QGuiApplication::clipboard()->setText("con permiso");
        QTRY_COMPARE_WITH_TIMEOUT(history.snapshot().size(), 1, 2000);
        QCOMPARE(history.snapshot()[0].toObject().value("text").toString(), QStringLiteral("con permiso"));

        const int id = history.snapshot()[0].toObject().value("id").toInt();

        QGuiApplication::clipboard()->setText("otra cosa");
        QCOMPARE(history.use(id), ClipboardHistory::Use::Done);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("con permiso"));
        QCOMPARE(history.use(9999), ClipboardHistory::Use::Gone);

        // Apagar «Recordar» olvida la lista.
        recording = false;
        QGuiApplication::clipboard()->setText("ya no");
        QTRY_COMPARE_WITH_TIMEOUT(history.snapshot().size(), 0, 2000);
    }

    void batteryKinds()
    {
        QCOMPARE(BatteryList::kindOf("Logitech MX Master 3"), QStringLiteral("mouse"));
        QCOMPARE(BatteryList::kindOf("Sony WH-1000XM4 Headset"), QStringLiteral("headphones"));
        QCOMPARE(BatteryList::kindOf("Keychron K2 Keyboard"), QStringLiteral("keyboard"));
        QCOMPARE(BatteryList::kindOf("DualSense Wireless Controller"), QStringLiteral("controller"));
        QCOMPARE(BatteryList::kindOf("Cosa"), QStringLiteral("other"));
    }

    void protectedProcessesCannotBeKilled()
    {
        QVERIFY(ProcessList::isProtected("systemd"));
        QVERIFY(ProcessList::isProtected("Xorg"));
        QVERIFY(ProcessList::isProtected("PhoneBoxAgent"));
        QVERIFY(ProcessList::isProtected("phonebox-server"));
        QVERIFY(!ProcessList::isProtected("firefox"));

        ProcessList list;

        QVERIFY(!list.killName("systemd").error.isEmpty());
        QCOMPARE(list.killName("systemd").killed, 0);
        QVERIFY(!list.killPid(1).error.isEmpty());
    }

#if defined(Q_OS_LINUX)
    void listsOurOwnProcessAndKillsAChild()
    {
        ProcessList list;
        const QJsonObject first = list.list(200);

        QVERIFY(first.value("total").toInt() > 5);

        bool foundSelf = false;

        for (const QJsonValue &group : first.value("groups").toArray())
            if (group.toObject().value("name").toString().startsWith("tst_phonebox_pc"))
                foundSelf = true;

        QVERIFY(foundSelf);

        // Un hijo propio: se termina y deja de existir.
        QProcess child;

        child.start("sleep", {"60"});
        QVERIFY(child.waitForStarted());

        const ProcessList::KillResult result = list.killPid(static_cast<int>(child.processId()));

        QCOMPARE(result.killed, 1);
        QVERIFY(child.waitForFinished(3000));

        const QJsonObject detail = list.detail("sleep");

        QCOMPARE(detail.value("name").toString(), QStringLiteral("sleep"));
    }
#endif

    void killIsRefusedUnlessAProcessesWidgetAllowsIt()
    {
        QProcess child;

        child.start("sleep", {"60"});
        QVERIFY(child.waitForStarted());

        const QString pid = QString::number(child.processId());
        AppCatalog apps;
        AudioControl audio;
        MediaControl media;
        ProcessList processes;
        bool handled = false;

        // Sin widget de procesos: 403.
        {
            ConfigStore config(configWith({"clock"}));
            ClipboardHistory clipboard([] { return false; });
            PcApi::Context context{apps, audio, clipboard, config, media, processes};
            const HttpResponse response = PcApi::handle(request("POST", "/api/procs/kill", "pid=" + pid), context, handled);

            QVERIFY(handled);
            QCOMPARE(response.status, 403);
            QCOMPARE(child.state(), QProcess::Running);
        }

        // Con el widget y allowKill apagado: también 403.
        {
            ConfigStore config(configWith({"processes"}, QJsonObject{{"allowKill", false}}));
            ClipboardHistory clipboard([] { return false; });
            PcApi::Context context{apps, audio, clipboard, config, media, processes};

            QCOMPARE(PcApi::handle(request("POST", "/api/procs/kill", "pid=" + pid), context, handled).status, 403);
            QCOMPARE(child.state(), QProcess::Running);
        }

#if defined(Q_OS_LINUX)
        // Con el widget y sin apagarlo: se termina.
        {
            ConfigStore config(configWith({"processes"}));
            ClipboardHistory clipboard([] { return false; });
            PcApi::Context context{apps, audio, clipboard, config, media, processes};

            QCOMPARE(PcApi::handle(request("POST", "/api/procs/kill", "pid=" + pid), context, handled).status, 200);
            QVERIFY(child.waitForFinished(3000));
        }
#else
        child.kill();
#endif
    }

    void openingAppsNeedsAnAppsWidgetAndClipboardNeedsRecording()
    {
        AppCatalog apps;
        AudioControl audio;
        MediaControl media;
        ProcessList processes;
        ConfigStore config(configWith({"clock"}));
        ClipboardHistory clipboard([] { return false; });
        PcApi::Context context{apps, audio, clipboard, config, media, processes};
        bool handled = false;

        QCOMPARE(PcApi::handle(request("POST", "/api/apps/open", "id=abc"), context, handled).status, 400);
        QCOMPARE(PcApi::handle(request("POST", "/api/clipboard/clear"), context, handled).status, 403);
        QCOMPARE(PcApi::handle(request("POST", "/api/clipboard/1", "widget=p/clipboard"), context, handled).status, 403);
        // El volumen por la fila de «Reproduciendo» está apagado sin su widget.
        QCOMPARE(PcApi::handle(request("POST", "/api/media/volume", "op=up"), context, handled).status, 404);

        const HttpResponse clip = PcApi::handle(request("GET", "/api/clipboard"), context, handled);
        const QJsonObject body = QJsonDocument::fromJson(clip.body).object();

        QVERIFY(!body.value("recording").toBool());
        QVERIFY(body.value("items").toArray().isEmpty());

        // Una ruta que no es de este grupo no se toca.
        PcApi::handle(request("GET", "/api/otra-cosa"), context, handled);
        QVERIFY(!handled);
    }

    void stateAndListsHaveTheShapeThePhoneExpects()
    {
        AppCatalog apps;
        AudioControl audio;
        MediaControl media;
        ProcessList processes;
        ConfigStore config(configWith({"clock"}));
        ClipboardHistory clipboard([] { return false; });
        PcApi::Context context{apps, audio, clipboard, config, media, processes};
        bool handled = false;
        const QJsonObject procs = QJsonDocument::fromJson(PcApi::handle(request("GET", "/api/procs", "top=5"), context, handled).body).object();
        const QJsonObject appsBody = QJsonDocument::fromJson(PcApi::handle(request("GET", "/api/apps"), context, handled).body).object();
        const QJsonObject batteries = QJsonDocument::fromJson(PcApi::handle(request("GET", "/api/batteries"), context, handled).body).object();
        const QJsonObject mediaBody = QJsonDocument::fromJson(PcApi::handle(request("GET", "/api/media"), context, handled).body).object();

        QVERIFY(procs.contains("total") && procs.contains("groupCount") && procs.value("groups").isArray());
        QVERIFY(appsBody.contains("supported") && appsBody.contains("canOpen") && appsBody.value("apps").isArray());
        QVERIFY(!appsBody.value("canOpen").toBool());
        QVERIFY(batteries.value("devices").isArray());
        QVERIFY(mediaBody.contains("media"));
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    TstPhoneboxPc test;

    return QTest::qExec(&test, argc, argv);
}

#include "tst_phonebox_pc.moc"
