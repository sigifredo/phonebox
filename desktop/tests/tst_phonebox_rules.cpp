

// own
#include <AutomationApi.hpp>
#include <ChargeGuard.hpp>
#include <DesktopProbes.hpp>
#include <HomeAssistantSwitch.hpp>
#include <PhoneBattery.hpp>
#include <PrivacyMonitor.hpp>
#include <PushStore.hpp>
#include <RuleEngine.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

class TstPhoneboxRules : public QObject
{
    Q_OBJECT

private:
    struct Fixture
    {
        QJsonArray rules;
        QDateTime now = QDateTime(QDate(2026, 12, 7), QTime(12, 0)); // un lunes
        QStringList processes;
        QStringList mic;
        double cpu = 0;
        double idle = 0;
        std::optional<MediaControl::Snapshot> media;
        QStringList shortcutsRun;
        QHash<QString, bool> toggles;
    };

    static RuleEngine *engine(PushStore &push, Fixture &f)
    {
        RuleEngine::Probes probes;

        probes.clock = [&f] { return f.now; };
        probes.cpu = [&f] { return f.cpu; };
        probes.idleSeconds = [&f] { return f.idle; };
        probes.media = [&f] { return f.media; };
        probes.micApps = [&f] { return f.mic; };
        probes.processes = [&f] { return f.processes; };

        RuleEngine::Actions actions;

        actions.rules = [&f] { return f.rules; };
        actions.runShortcut = [&f](const QString &id) {
            f.shortcutsRun.append(id);
            f.toggles[id] = !f.toggles.value(id);

            return QString();
        };
        actions.shortcutState = [&f](const QString &id) -> std::optional<bool> { return f.toggles.contains(id) ? std::optional<bool>(f.toggles.value(id)) : std::nullopt; };

        return new RuleEngine(push, probes, actions);
    }

    static QList<PushStore::Event> events(PushStore &push, const QString &kind)
    {
        QList<PushStore::Event> out;

        for (const PushStore::Event &event : push.since(0))
            if (event.kind == kind)
                out.append(event);

        return out;
    }

    static QJsonObject rule(const QString &id, const QString &when, const QString &then, const QJsonObject &extra = {})
    {
        QJsonObject out{{"id", id}, {"when", when}, {"then", then}};

        for (auto it = extra.begin(); it != extra.end(); ++it)
            out[it.key()] = it.value();

        return out;
    }

private slots:
    void alsaCaptureOwnersAreRead()
    {
        QCOMPARE(PrivacyMonitor::alsaOwner("owner_pid   : 1234\nclosed"), 0);
        QCOMPARE(PrivacyMonitor::alsaOwner("state: RUNNING\nowner_pid   : 1234\n"), 1234);
        QCOMPARE(PrivacyMonitor::alsaOwner("state: RUNNING\n"), -1);
        QCOMPARE(PrivacyMonitor::alsaOwner("closed"), 0);
    }

    void apiStoresTheBatteryAndPausesRules()
    {
        PhoneBattery::reset();

        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));
        ChargeGuard guard({{}, [] { return QJsonObject(); }, [](const QString &) { return QString(); }, [] { return PhoneBattery::last(); }, {}});
        AutomationApi::Context context{guard, *rules};
        bool handled = false;
        HttpRequest request;

        request.method = "POST";
        request.path = "/api/phone/battery";
        request.query = QUrlQuery("level=77&plugged=true&temp=38.5&source=USB&usb=Connected");
        QCOMPARE(AutomationApi::handle(request, context, handled).status, 200);
        QVERIFY(PhoneBattery::last());
        QCOMPARE(PhoneBattery::last()->level, 77);
        QVERIFY(PhoneBattery::last()->plugged);
        QCOMPARE(PhoneBattery::last()->temp, 38.5);
        QCOMPARE(PhoneBattery::last()->source, QStringLiteral("usb"));

        request.query = QUrlQuery("plugged=true");
        QCOMPARE(AutomationApi::handle(request, context, handled).status, 400);

        request.path = "/api/rules/pause";
        request.query = QUrlQuery("minutes=15");

        const QJsonObject paused = QJsonDocument::fromJson(AutomationApi::handle(request, context, handled).body).object();

        QVERIFY(paused.value("pausedUntil").toDouble() > 0);
        request.query = QUrlQuery("minutes=0");
        QVERIFY(QJsonDocument::fromJson(AutomationApi::handle(request, context, handled).body).object().value("pausedUntil").isNull());

        request.path = "/api/rules/test";
        request.body = R"({"then":"night"})";
        QCOMPARE(AutomationApi::handle(request, context, handled).status, 400);
        request.body = R"({"then":"notify","text":"hola"})";
        QCOMPARE(AutomationApi::handle(request, context, handled).status, 200);
        QCOMPARE(events(push, "notify").size(), 1);
        request.body = R"({"then":"borrar"})";
        QCOMPARE(AutomationApi::handle(request, context, handled).status, 400);

        request.path = "/api/charge/test";
        request.query = QUrlQuery("action=raro");
        QCOMPARE(AutomationApi::handle(request, context, handled).status, 400);

        request.method = "GET";
        request.path = "/api/otra";
        AutomationApi::handle(request, context, handled);
        QVERIFY(!handled);

        PhoneBattery::reset();
    }

    void aProcessRuleGoesToAPageAndBackWhenItEnds()
    {
        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));

        f.rules = QJsonArray{rule("zoom", "process-running", "goto", {{"match", "zoom|teams"}, {"page", "meeting"}, {"name", "Reunión"}})};

        rules->evaluate();
        QVERIFY(rules->active().isEmpty());
        QVERIFY(events(push, "goto").isEmpty());

        f.processes = {"firefox", "Zoom"};
        rules->evaluate();
        QCOMPARE(rules->active(), QStringList{"zoom"});
        QCOMPARE(events(push, "goto").size(), 1);

        const QJsonObject data = events(push, "goto")[0].data.toObject();

        QCOMPARE(data.value("page").toString(), QStringLiteral("meeting"));
        QCOMPARE(data.value("rule").toString(), QStringLiteral("zoom"));
        QVERIFY(data.value("hold").toBool());
        QCOMPARE(data.value("name").toString(), QStringLiteral("Reunión"));
        QCOMPARE(data.value("priority").toInt(), 5);

        // Sigue activa: no vuelve a actuar.
        rules->evaluate();
        QCOMPARE(events(push, "goto").size(), 1);

        // Al terminar, espera la suelta (4 s) y vuelve a la página en que estaba.
        f.processes = {"firefox"};
        rules->evaluate();
        QCOMPARE(rules->active(), QStringList{"zoom"});
        QVERIFY(events(push, "back").isEmpty());
        f.now = f.now.addSecs(RuleEngine::ReleaseSec + 1);
        rules->evaluate();
        QVERIFY(rules->active().isEmpty());
        QCOMPARE(events(push, "back").size(), 1);
    }

    void aPushRuleSetsAndRemovesTheValue()
    {
        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));

        f.rules = QJsonArray{rule("playing", "media-playing", "push", {{"key", "now.playing"}, {"pushValue", "{detail}"}})};
        MediaControl::Snapshot media;

        media.playing = true;
        media.title = "Canción";
        media.artist = "Artista";
        media.app = "spotify";
        f.media = media;

        rules->evaluate();
        QCOMPARE(push.get("now.playing").data.toString(), QStringLiteral("Canción · Artista"));

        f.media->playing = false;
        rules->evaluate();
        f.now = f.now.addSecs(10);
        rules->evaluate();
        QVERIFY(push.get("now.playing").data.isUndefined());
    }

    void aToggleShortcutIsNotPressedTwiceAndIsSwitchedBack()
    {
        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));

        f.rules = QJsonArray{rule("lamp", "mic-in-use", "shortcut", {{"shortcut", "lamp"}})};
        f.toggles["lamp"] = false;
        f.mic = {"zoom"};
        rules->evaluate();
        QCOMPARE(f.shortcutsRun, QStringList{"lamp"});
        QVERIFY(f.toggles["lamp"]);

        f.mic = {};
        rules->evaluate();
        f.now = f.now.addSecs(10);
        rules->evaluate();
        QCOMPARE(f.shortcutsRun, (QStringList{"lamp", "lamp"}));
        QVERIFY(!f.toggles["lamp"]);

        // Ya encendida a mano: la regla no la apaga con otra pulsación.
        f.toggles["lamp"] = true;
        f.shortcutsRun.clear();
        f.mic = {"zoom"};
        f.rules = QJsonArray{rule("lamp2", "mic-in-use", "shortcut", {{"shortcut", "lamp"}})};
        rules->evaluate();
        QVERIFY(f.shortcutsRun.isEmpty());
    }

    void chargeGuardDecidesLikeTheDotNetAgent()
    {
        const auto report = [](int level, bool plugged, qint64 at) { return std::optional<PhoneBattery::Report>(PhoneBattery::Report{at, level, plugged, QString(), -1, QString()}); };

        // Lleno y enchufado: se corta; vacío y sin enchufar: se enciende.
        QCOMPARE(ChargeGuard::decide(50, 80, report(80, true, 1000), 2000, "", 0), QStringLiteral("off"));
        QCOMPARE(ChargeGuard::decide(50, 80, report(50, false, 1000), 2000, "off", 0), QStringLiteral("on"));
        QCOMPARE(ChargeGuard::decide(50, 80, report(65, true, 1000), 2000, "", 0), QString());
        // Ya cortada: no se repite hasta pasado el reintento.
        QCOMPARE(ChargeGuard::decide(50, 80, report(85, true, 1000), 2000, "off", 1500), QString());
        QCOMPARE(ChargeGuard::decide(50, 80, report(85, true, ChargeGuard::RetryMs + 2000), ChargeGuard::RetryMs + 3000, "off", 1500), QStringLiteral("off"));
        // Sin informes recientes con la corriente cortada: se devuelve.
        QCOMPARE(ChargeGuard::decide(50, 80, std::nullopt, 2000, "off", 0), QStringLiteral("on"));
        QCOMPARE(ChargeGuard::decide(50, 80, report(80, true, 1000), 1000 + ChargeGuard::SilentMs + 1, "off", 0), QStringLiteral("on"));
        QCOMPARE(ChargeGuard::decide(50, 80, std::nullopt, 2000, "on", 0), QString());
    }

    void chargeGuardSwitchesWithShortcutsAndReportsErrors()
    {
        QStringList ran;
        QJsonObject charge{{"enabled", true}, {"method", "shortcuts"}, {"onShortcut", "p-on"}, {"offShortcut", "p-off"}, {"min", 50}, {"max", 80}};
        qint64 now = 10000000;
        std::optional<PhoneBattery::Report> report = PhoneBattery::Report{now, 90, true, QString(), -1, QString()};
        ChargeGuard guard({[&now] { return now; }, [&charge] { return charge; }, [&ran](const QString &id) { ran.append(id); return QString(); }, [&report] { return report; }, {}});

        guard.check();
        QCOMPARE(ran, QStringList{"p-off"});
        QCOMPARE(guard.status().value("power").toString(), QStringLiteral("off"));

        // Al apagar la protección con la corriente cortada, se devuelve.
        charge["enabled"] = false;
        guard.check();
        QCOMPARE(ran, (QStringList{"p-off", "p-on"}));
        QCOMPARE(guard.status().value("power").toString(), QStringLiteral("on"));

        // Un atajo sin configurar es un error a la vista y no cambia el estado.
        charge["enabled"] = true;
        charge["offShortcut"] = "";
        guard.check();
        QVERIFY(!guard.status().value("error").isNull());
        QCOMPARE(guard.status().value("power").toString(), QStringLiteral("on"));

        charge["method"] = "ha";
        QVERIFY(!guard.switchPower("off").isEmpty());
        QCOMPARE(guard.switchPower("raro"), QStringLiteral("unknown action"));
    }

    void cooldownDaysAndWindowsGateARule()
    {
        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));

        f.rules = QJsonArray{rule("r", "always", "notify", {{"cooldownMin", 5}, {"days", "tue,wed"}, {"during", "09:00-10:00"}})};

        // Lunes a las 12:00: ni el día ni la hora.
        rules->evaluate();
        QVERIFY(events(push, "notify").isEmpty());

        f.now = QDateTime(QDate(2026, 12, 8), QTime(9, 30)); // martes
        rules->evaluate();
        QCOMPARE(events(push, "notify").size(), 1);

        // Termina y enfría: no actúa otra vez hasta pasados 5 min.
        f.now = QDateTime(QDate(2026, 12, 8), QTime(10, 30));
        rules->evaluate();
        f.now = QDateTime(QDate(2026, 12, 8), QTime(9, 31));
        rules->evaluate();
        QCOMPARE(events(push, "notify").size(), 1);
    }

    void daysAreNormalized()
    {
        QCOMPARE(RuleEngine::normalizeDays("weekdays"), QStringLiteral("mon,tue,wed,thu,fri"));
        QCOMPARE(RuleEngine::normalizeDays("sun sat"), QStringLiteral("sat,sun"));
        QCOMPARE(RuleEngine::normalizeDays("mon,tue,wed,thu,fri,sat,sun"), QString());
        QCOMPARE(RuleEngine::normalizeDays("xyz"), QString());
        QVERIFY(RuleEngine::onDay("mon,wed", 1));
        QVERIFY(!RuleEngine::onDay("mon,wed", 2));
        QVERIFY(RuleEngine::onDay("", 7));
    }

    void homeAssistantSwitchesThePlug()
    {
        QCOMPARE(HomeAssistantSwitch::serviceUrl("http://ha.local:8123/", true), QStringLiteral("http://ha.local:8123/api/services/homeassistant/turn_on"));
        QCOMPARE(HomeAssistantSwitch::serviceUrl("https://ha.example/x//", false), QStringLiteral("https://ha.example/x/api/services/homeassistant/turn_off"));
        QVERIFY(HomeAssistantSwitch::serviceUrl("ha.local", true).isEmpty());
        QVERIFY(HomeAssistantSwitch::serviceUrl("ftp://ha.local", true).isEmpty());
        QCOMPARE(HomeAssistantSwitch::turn("http://127.0.0.1:1", "t", "plug", true), QStringLiteral("not an entity id"));
        QVERIFY(!HomeAssistantSwitch::turn("http://127.0.0.1:1", "t", "switch.plug", true).isEmpty());

        QString asked;
        QJsonObject charge{{"enabled", true}, {"method", "ha"}, {"entity", "switch.plug"}};
        std::optional<PhoneBattery::Report> report = PhoneBattery::Report{1, 95, true, QString(), -1, QString()};
        ChargeGuard guard({[] { return qint64(1); }, [&charge] { return charge; }, [](const QString &) { return QString(); }, [&report] { return report; }, [&asked](const QString &entity, bool on) { asked = entity + (on ? ":on" : ":off"); return QString(); }});

        guard.check();
        QCOMPARE(asked, QStringLiteral("switch.plug:off"));
        QCOMPARE(guard.status().value("power").toString(), QStringLiteral("off"));
    }

    void idleParsing()
    {
        QCOMPARE(DesktopProbes::parseIdle("5000\n"), 5.0);
        QCOMPARE(DesktopProbes::parseIdle("nada"), 0.0);
        QCOMPARE(DesktopProbes::parseIdle(""), 0.0);
    }

    void notifyUsesDetailAndLevel()
    {
        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));

        f.rules = QJsonArray{rule("cpu", "cpu-above", "notify", {{"value", 90}, {"forSec", 0}, {"text", "Alto: {detail}"}, {"level", "warn"}, {"name", "CPU"}, {"whileActive", false}})};
        f.cpu = 95;

        // La CPU espera 15 s a que la subida se sostenga, salvo que la regla traiga su propio «durante» (forSec 0 lo deja en 15).
        rules->evaluate();
        QVERIFY(events(push, "notify").isEmpty());
        f.now = f.now.addSecs(16);
        rules->evaluate();
        QCOMPARE(events(push, "notify").size(), 1);

        const QJsonObject data = events(push, "notify")[0].data.toObject();

        QCOMPARE(data.value("title").toString(), QStringLiteral("CPU"));
        QCOMPARE(data.value("text").toString(), QStringLiteral("Alto: CPU 95%"));
        QCOMPARE(data.value("level").toString(), QStringLiteral("warn"));
        QVERIFY(data.value("wake").toBool());
        QVERIFY(!data.contains("sound"));
    }

    void pausingEndsRulesAndStopsThem()
    {
        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));

        f.rules = QJsonArray{rule("r", "always", "goto", {{"page", "p"}})};
        rules->evaluate();
        QCOMPARE(rules->active(), QStringList{"r"});

        rules->pause(30);
        QVERIFY(rules->pausedUntil() > 0);
        rules->evaluate();
        QVERIFY(rules->active().isEmpty());
        QCOMPARE(events(push, "back").size(), 1);

        rules->pause(0);
        QCOMPARE(rules->pausedUntil(), 0);
        rules->evaluate();
        QCOMPARE(rules->active(), QStringList{"r"});
    }

    void privacyIsNullUntilSomethingAsksForIt()
    {
        QPair<bool, bool> wanted{false, false};
        PrivacyMonitor monitor([&wanted] { return wanted; });

        monitor.refresh();
        QVERIFY(monitor.json().isNull());

        wanted = {true, false};
        monitor.refresh();
        QVERIFY(monitor.json().isObject());
        QVERIFY(monitor.json().toObject().contains("micApps"));
    }

    void pushValuesAreCompared()
    {
        QVERIFY(RuleEngine::compare(5, ">", "3"));
        QVERIFY(!RuleEngine::compare(5, "<", "3"));
        QVERIFY(RuleEngine::compare("12", ">=", "12"));
        QVERIFY(RuleEngine::compare("Hola", "=", "hola"));
        QVERIFY(RuleEngine::compare("a", "!=", "b"));
        QVERIFY(RuleEngine::compare(QJsonObject{{"value", 7}}, ">", "6"));
        QVERIFY(!RuleEngine::compare("abc", ">", "1"));
        QVERIFY(!RuleEngine::compare(1, "??", "1"));
    }

    void staleNeedsTimeSinceStartAndAValidKey()
    {
        QString detail;

        QVERIFY(!RuleEngine::stale("mi.clave", 0, "60", 100000, 99000, detail));
        QVERIFY(RuleEngine::stale("mi.clave", 0, "60", 200000, 100000, detail));
        QCOMPARE(detail, QStringLiteral("mi.clave: no value"));
        QVERIFY(RuleEngine::stale("mi.clave", 1000, "60", 200000, 0, detail));
        QVERIFY(detail.contains("no update for"));
        QVERIFY(!RuleEngine::stale("mala clave!", 0, "60", 200000, 0, detail));
        QVERIFY(!RuleEngine::stale("k", 0, "-5", 200000, 0, detail));
        QVERIFY(!RuleEngine::stale("k", 0, "abc", 200000, 0, detail));
    }

    void timeWindowsWrapPastMidnight()
    {
        QVERIFY(RuleEngine::inWindow("22:00-07:00", QTime(23, 30)));
        QVERIFY(RuleEngine::inWindow("22:00-07:00", QTime(3, 0)));
        QVERIFY(!RuleEngine::inWindow("22:00-07:00", QTime(12, 0)));
        QVERIFY(RuleEngine::inWindow("08:30", QTime(8, 30)));
        QVERIFY(!RuleEngine::inWindow("08:30", QTime(8, 31)));
        QVERIFY(RuleEngine::inWindow("20:00-24:00", QTime(23, 59)));
        QVERIFY(!RuleEngine::inWindow("25:00-26:00", QTime(1, 0)));
        QVERIFY(!RuleEngine::inWindow("a-b-c", QTime(1, 0)));
    }

    void unknownTriggersAndActionsAreIgnored()
    {
        PushStore push;
        Fixture f;
        std::unique_ptr<RuleEngine> rules(engine(push, f));

        f.rules = QJsonArray{rule("a", "no-existe", "notify"), rule("b", "always", "no-existe"), rule("c", "always", "notify", {{"enabled", false}})};
        rules->evaluate();
        QVERIFY(rules->active().isEmpty());
        QVERIFY(push.since(0).isEmpty());
    }
};

QTEST_MAIN(TstPhoneboxRules)

#include "tst_phonebox_rules.moc"
