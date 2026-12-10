

// own
#include <Agent.hpp>
#include <AppPaths.hpp>
#include <SettingsWindow.hpp>

// qt
#include <QApplication>
#include <QCheckBox>
#include <QFile>
#include <QJsonArray>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxSettings : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Agent> agent_;
    QTemporaryDir dir_;
    std::unique_ptr<SettingsWindow> window_;

    QPushButton *button(const char *name) { return window_->findChild<QPushButton *>(QLatin1String(name)); }

    static int freePort()
    {
        QTcpServer server;

        server.listen(QHostAddress::LocalHost, 0);

        return server.serverPort();
    }

private slots:
    void cleanupTestCase()
    {
        window_.reset();
        agent_->stop();
        agent_.reset();
    }

    void discardRestoresTheFile()
    {
        QLineEdit *adb = nullptr;

        for (QLineEdit *edit : window_->findChildren<QLineEdit *>())
            if (edit->placeholderText().contains(QStringLiteral("adb")) || edit->placeholderText().contains(QStringLiteral("find")) || edit->placeholderText().contains(QStringLiteral("buscarlo")))
                adb = edit;

        QVERIFY(adb);

        adb->setText(QStringLiteral("/no/guardar/adb"));
        emit adb->textEdited(adb->text());
        QVERIFY(button("save")->isEnabled());

        button("discard")->click();

        QVERIFY(adb->text().isEmpty());
        QVERIFY(!button("save")->isEnabled());
        QVERIFY(agent_->config().get().value("adbPath").isNull() || agent_->config().get().value("adbPath").toString().isEmpty());
    }

    void editingEnablesSaveAndPersists()
    {
        auto boxes = window_->findChildren<QCheckBox *>();
        QCheckBox *wifi = nullptr;

        for (QCheckBox *box : boxes)
            if (box->text().contains(QStringLiteral("Wi-Fi")))
                wifi = box;

        QVERIFY(wifi);
        QVERIFY(!agent_->config().get().value("lan").toObject().value("enabled").toBool());

        wifi->click();
        QVERIFY(button("save")->isEnabled());
        QVERIFY(button("discard")->isEnabled());

        const QString before = agent_->config().version();

        button("save")->click();

        QVERIFY(agent_->config().get().value("lan").toObject().value("enabled").toBool());
        QVERIFY(agent_->config().version() != before);
        QVERIFY(!button("save")->isEnabled());
        // El agente no lo abre hasta reiniciar: lo sabe y lo dice.
        QVERIFY(!agent_->pairingContext().active);
    }

    void ignoredSerialsAreSavedOnePerLine()
    {
        auto *serials = window_->findChild<QPlainTextEdit *>(QStringLiteral("ignoredSerials"));

        QVERIFY(serials);

        serials->setPlainText(QStringLiteral("ABC123\n\n  XYZ789  \n"));
        button("save")->click();

        const QJsonArray saved = agent_->config().get().value("ignoredDeviceSerials").toArray();

        QCOMPARE(saved.size(), 2);
        QCOMPARE(saved[0].toString(), QStringLiteral("ABC123"));
        QCOMPARE(saved[1].toString(), QStringLiteral("XYZ789"));
        QCOMPARE(serials->toPlainText(), QStringLiteral("ABC123\nXYZ789"));
    }

    void initTestCase()
    {
        QVERIFY(dir_.isValid());

        AppPaths::setConfigPath(dir_.filePath(QStringLiteral("config.json")));
        agent_ = std::make_unique<Agent>(freePort());
        QVERIFY2(agent_->start().isEmpty(), "el agente no arrancó");
        window_ = std::make_unique<SettingsWindow>(*agent_);
        window_->present();
    }

    void saveAndDiscardStartDisabled()
    {
        QVERIFY(!button("save")->isEnabled());
        QVERIFY(!button("discard")->isEnabled());
    }

    void unknownSectionsSurviveASave()
    {
        QFile file(AppPaths::configPath());

        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll().contains("pages"));
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    TstPhoneboxSettings test;

    return QTest::qExec(&test, argc, argv);
}

#include "tst_phonebox_settings.moc"
