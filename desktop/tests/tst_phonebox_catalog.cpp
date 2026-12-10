

// own
#include <GridLayout.hpp>
#include <WidgetCatalog.hpp>

// qt
#include <QTest>

class TstPhoneboxCatalog : public QObject
{
    Q_OBJECT

private slots:
    void categoriesAreInOrderAndUnique()
    {
        const QStringList categories = WidgetCatalog::categories();

        QVERIFY(categories.contains("Time"));
        QVERIFY(categories.contains("Computer"));
        QCOMPARE(categories.size(), QSet<QString>(categories.begin(), categories.end()).size());
    }

    void clampKeepsInsideTheGridAndAboveTheMinimum()
    {
        QCOMPARE(GridLayout::clamp(QRect(10, 5, 4, 3), 2, 2, 12, 6), QRect(8, 3, 4, 3));
        QCOMPARE(GridLayout::clamp(QRect(-3, -1, 1, 1), 2, 2, 12, 6), QRect(0, 0, 2, 2));
        QCOMPARE(GridLayout::clamp(QRect(0, 0, 20, 20), 2, 2, 12, 6), QRect(0, 0, 12, 6));
    }

    void defaultsHaveEveryOption()
    {
        const WidgetCatalog::Info *clock = WidgetCatalog::find("clock");
        const QJsonObject defaults = WidgetCatalog::defaultOptions("clock");

        for (const WidgetCatalog::Option &option : clock->options)
            QVERIFY2(defaults.contains(option.key), qPrintable(option.key));

        QVERIFY(WidgetCatalog::defaultOptions("no-existe").isEmpty());
    }

    void findsByType()
    {
        const WidgetCatalog::Info *clock = WidgetCatalog::find("clock");

        QVERIFY(clock);
        QVERIFY(!clock->options.isEmpty());
        QVERIFY(!WidgetCatalog::find("no-existe"));
    }

    void firstFreeScansRows()
    {
        QList<QRect> others{QRect(0, 0, 6, 2)};

        QCOMPARE(GridLayout::firstFree(others, 6, 2, 12, 6), QRect(6, 0, 6, 2));

        others.append(QRect(6, 0, 6, 2));
        QCOMPARE(GridLayout::firstFree(others, 3, 2, 12, 6), QRect(0, 2, 3, 2));
        QCOMPARE(GridLayout::firstFree(others, 12, 4, 12, 6), QRect(0, 2, 12, 4));
        QVERIFY(GridLayout::firstFree(others, 12, 5, 12, 6).isNull());
        QVERIFY(GridLayout::firstFree({}, 13, 1, 12, 6).isNull());
    }

    void gridFitsAndCollides()
    {
        const QList<QRect> others{QRect(0, 0, 4, 2), QRect(4, 0, 4, 2)};

        QVERIFY(GridLayout::fits(QRect(8, 0, 4, 2), others, 12, 6));
        QVERIFY(!GridLayout::fits(QRect(3, 0, 2, 2), others, 12, 6));
        QVERIFY(!GridLayout::fits(QRect(10, 0, 4, 2), others, 12, 6));
        QVERIFY(!GridLayout::fits(QRect(-1, 0, 2, 2), others, 12, 6));
        QVERIFY(!GridLayout::fits(QRect(0, 5, 2, 2), others, 12, 6));
        QVERIFY(!GridLayout::fits(QRect(0, 0, 0, 2), others, 12, 6));
        // Tocar el borde no es pisar.
        QVERIFY(GridLayout::fits(QRect(0, 2, 4, 2), others, 12, 6));
    }

    void loadsEveryWidgetWithItsSize()
    {
        const QList<WidgetCatalog::Info> &all = WidgetCatalog::all();

        QVERIFY(all.size() > 100);

        for (const WidgetCatalog::Info &info : all)
        {
            QVERIFY2(!info.type.isEmpty() && !info.name.isEmpty(), qPrintable(info.type));
            QVERIFY2(info.minW >= 1 && info.minH >= 1 && info.w >= info.minW && info.h >= info.minH, qPrintable(info.type));
            QVERIFY2(info.w <= 12, qPrintable(info.type));
        }
    }

    void optionDetails()
    {
        const WidgetCatalog::Info *stat = WidgetCatalog::find("stat");
        const WidgetCatalog::Option *metric = nullptr;
        const WidgetCatalog::Option *net = nullptr;

        for (const WidgetCatalog::Option &option : stat->options)
        {
            if (option.key == "metric")
                metric = &option;
            if (option.key == "netMinKBps")
                net = &option;
        }

        QVERIFY(metric && net);
        QCOMPARE(metric->type, QStringLiteral("select"));
        QVERIFY(!metric->choices.isEmpty());
        QVERIFY(net->anyStep);
        QVERIFY(net->hasMin);

        // showWhen: la escala de red solo se muestra con la métrica de red.
        QVERIFY(WidgetCatalog::shown(*net, QJsonObject{{"metric", "net"}}));
        QVERIFY(!WidgetCatalog::shown(*net, QJsonObject{{"metric", "cpu"}}));
        QVERIFY(WidgetCatalog::shown(*metric, {}));
    }

    void rowsGrowWithTheWidgets()
    {
        QCOMPARE(GridLayout::rowsFor({}, 6, 18), 6);
        QCOMPARE(GridLayout::rowsFor({QRect(0, 4, 4, 5)}, 6, 18), 9);
        QCOMPARE(GridLayout::rowsFor({QRect(0, 20, 4, 5)}, 6, 18), 18);
    }

    void templatesBuildPages()
    {
        const QJsonArray templates = WidgetCatalog::templates();

        QVERIFY(templates.size() >= 5);

        for (const QJsonValue &value : templates)
        {
            const QJsonObject page = value.toObject();

            QVERIFY(!page.value("id").toString().isEmpty());

            for (const QJsonValue &widget : page.value("widgets").toArray())
                QVERIFY2(WidgetCatalog::find(widget.toObject().value("type").toString()), qPrintable(page.value("id").toString()));
        }
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxCatalog)

#include "tst_phonebox_catalog.moc"
