

// own
#include <OptionsForm.hpp>

// qt
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QJsonArray>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTest>

class TstPhoneboxOptions : public QObject
{
    Q_OBJECT

private slots:
    void aNewWidgetGetsEveryDefault()
    {
        OptionsForm form;

        form.setWidget("clock", {}, {}, {});

        const QJsonObject defaults = WidgetCatalog::defaultOptions("clock");

        QCOMPARE(form.options(), defaults);
    }

    void editingAChecksBoxUpdatesTheValueAndSignals()
    {
        OptionsForm form;

        form.setWidget("clock", {}, {}, {});

        QSignalSpy spy(&form, &OptionsForm::edited);
        const QCheckBox *seconds = nullptr;

        for (const QCheckBox *box : form.findChildren<QCheckBox *>())
            if (!box->property("id").isValid())
                seconds = box;

        QVERIFY(seconds);

        const WidgetCatalog::Info *clock = WidgetCatalog::find("clock");
        QString key;

        for (const WidgetCatalog::Option &option : clock->options)
            if (option.type == "bool")
            {
                key = option.key;
                break;
            }

        const bool before = form.options().value(key).toBool();

        form.findChildren<QCheckBox *>().first()->click();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(form.options().value(key).toBool(), !before);
    }

    void linesAndMultiAreArrays()
    {
        OptionsForm form;

        form.setWidget("worldclock", {}, {}, {});

        auto *lines = form.findChild<QPlainTextEdit *>();

        QVERIFY(lines);
        lines->setPlainText("Madrid=Europe/Madrid\n\n Tokyo=Asia/Tokyo ");

        const QJsonArray zones = form.options().value("zones").toArray();

        QCOMPARE(zones.size(), 2);
        QCOMPARE(zones[1].toString(), QStringLiteral("Tokyo=Asia/Tokyo"));
    }

    void savedValuesWinOverDefaults()
    {
        OptionsForm form;
        const WidgetCatalog::Info *clock = WidgetCatalog::find("clock");
        const QString key = clock->options.first().key;

        form.setWidget("clock", QJsonObject{{key, "valor-guardado"}, {"desconocida", 5}}, {}, {});

        QCOMPARE(form.options().value(key).toString(), QStringLiteral("valor-guardado"));
        // Una opción que el catálogo no conoce se conserva.
        QCOMPARE(form.options().value("desconocida").toInt(), 5);
    }

    void shortcutAndPagesEditorsUseTheGivenEntries()
    {
        const WidgetCatalog::Info *info = nullptr;

        for (const WidgetCatalog::Info &candidate : WidgetCatalog::all())
            for (const WidgetCatalog::Option &option : candidate.options)
                if (option.type == "shortcuts")
                    info = &candidate;

        QVERIFY(info);

        OptionsForm form;

        form.setWidget(info->type, {}, {{"a", "Alfa"}, {"b", "Beta"}}, {});

        QCheckBox *alfa = nullptr;

        for (QCheckBox *box : form.findChildren<QCheckBox *>())
            if (box->text() == "Alfa")
                alfa = box;

        QVERIFY(alfa);

        alfa->click();

        for (const WidgetCatalog::Option &option : info->options)
            if (option.type == "shortcuts")
                QCOMPARE(form.options().value(option.key).toArray(), QJsonArray{"a"});
    }

    void showWhenHidesAndShowsRows()
    {
        OptionsForm form;

        form.setWidget("stat", QJsonObject{{"metric", "cpu"}}, {}, {});
        form.show();

        const auto labelVisible = [&form](const QString &text)
        {
            for (QLabel *label : form.findChildren<QLabel *>())
                if (label->text().contains(text))
                    return label->isVisible();

            return false;
        };

        QVERIFY(!labelVisible("Minimum network chart scale"));

        // Elegir "net" muestra la escala de red.
        auto *metric = form.findChild<QComboBox *>();

        metric->setCurrentIndex(metric->findData("net"));
        emit metric->activated(metric->currentIndex());
        QVERIFY(labelVisible("Minimum network chart scale"));
    }

    void unknownTypeIsEmptyAndHarmless()
    {
        OptionsForm form;

        form.setWidget("no-existe", QJsonObject{{"x", 1}}, {}, {});

        QCOMPARE(form.options(), (QJsonObject{{"x", 1}}));
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    TstPhoneboxOptions test;

    return QTest::qExec(&test, argc, argv);
}

#include "tst_phonebox_options.moc"
