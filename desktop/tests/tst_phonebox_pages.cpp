

// own
#include <PageCanvas.hpp>
#include <PagesPage.hpp>
#include <WidgetCatalog.hpp>

// qt
#include <QApplication>
#include <QCheckBox>
#include <QJsonArray>
#include <QMenu>
#include <QSignalSpy>
#include <QTest>

class TstPhoneboxPages : public QObject
{
    Q_OBJECT

private:
    // Una posición de la rejilla en píxeles de la vista, que está escalada para que las columnas quepan a lo ancho.
    static QPoint cell(const PageCanvas &canvas, int x, int y, int dx = 10, int dy = 10) { return canvas.mapFromScene(QPointF(x * PageCanvas::Cell + dx, y * PageCanvas::Cell + dy)); }

    static QRect rect(const QJsonObject &w) { return QRect(w.value("x").toInt(), w.value("y").toInt(), w.value("w").toInt(), w.value("h").toInt()); }
    static QJsonObject widget(const QString &id, const QString &type, int x, int y, int w, int h) { return QJsonObject{{"id", id}, {"type", type}, {"x", x}, {"y", y}, {"w", w}, {"h", h}, {"options", QJsonObject()}}; }

private slots:
    void addingATemplateGivesAPageWithFullOptions()
    {
        PagesPage page;
        QJsonObject out;

        page.load(QJsonObject{{"pages", QJsonArray()}});

        // El menú del botón + trae la plantilla: se dispara su acción.
        QPushButton *add = nullptr;

        for (QPushButton *button : page.findChildren<QPushButton *>())
            if (button->text() == "+")
                add = button;

        QVERIFY(add && add->menu());

        QAction *home = nullptr;

        for (QAction *action : add->menu()->actions())
            if (action->text().contains("Home"))
                home = action;

        QVERIFY(home);
        home->trigger();
        page.store(out);

        const QJsonArray pages = out.value("pages").toArray();

        QCOMPARE(pages.size(), 1);
        QCOMPARE(pages[0].toObject().value("id").toString(), QStringLiteral("home"));

        const QJsonArray widgets = pages[0].toObject().value("widgets").toArray();

        QVERIFY(widgets.size() >= 4);

        for (const QJsonValue &value : widgets)
        {
            const QJsonObject w = value.toObject();

            QVERIFY(!w.value("id").toString().isEmpty());
            // Las opciones por defecto del catálogo están completas.
            const QJsonObject defaults = WidgetCatalog::defaultOptions(w.value("type").toString());

            for (const QString &key : defaults.keys())
                QVERIFY2(w.value("options").toObject().contains(key), qPrintable(w.value("type").toString() + "." + key));
        }
    }

    void addPlacesAtTheFirstFreeSpotWithDefaults()
    {
        PageCanvas canvas;

        canvas.setWidgets({}, false);
        QVERIFY(canvas.addWidget("clock"));

        const QJsonObject first = canvas.widgets()[0].toObject();
        const WidgetCatalog::Info *clock = WidgetCatalog::find("clock");

        QCOMPARE(rect(first), QRect(0, 0, clock->w, clock->h));
        QCOMPARE(first.value("options").toObject(), WidgetCatalog::defaultOptions("clock"));
        QCOMPARE(first.value("id").toString(), QStringLiteral("clock"));

        QVERIFY(canvas.addWidget("clock"));
        QCOMPARE(canvas.widgets()[1].toObject().value("id").toString(), QStringLiteral("clock-2"));
        QVERIFY(!rect(canvas.widgets()[1].toObject()).intersects(rect(first)));
        QVERIFY(!canvas.addWidget("no-existe"));
        QCOMPARE(canvas.selected(), 1);
    }

    void aFullPageRefusesMoreWidgets()
    {
        PageCanvas canvas;
        QJsonArray full;

        for (int y = 0; y < 18; ++y)
            full.append(widget(QStringLiteral("w%1").arg(y), "clock", 0, y, 12, 1));

        canvas.setWidgets(full, false);
        QVERIFY(!canvas.addWidget("clock"));
        QCOMPARE(canvas.widgets().size(), 18);
    }

    void clickingTheEmptyGridClearsTheSelection()
    {
        PageCanvas canvas;

        canvas.resize(700, 500);
        canvas.show();
        canvas.setWidgets(QJsonArray{widget("a", "clock", 0, 0, 3, 2)}, false);
        canvas.select(0);

        QSignalSpy selection(&canvas, &PageCanvas::selectionChanged);

        QTest::mouseClick(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 9, 4));
        QCOMPARE(canvas.selected(), -1);
        QCOMPARE(selection.count(), 1);
    }

    void dragCannotLeaveTheGridOrOverlap()
    {
        PageCanvas canvas;

        canvas.resize(700, 500);
        canvas.show();
        canvas.setWidgets(QJsonArray{widget("a", "clock", 0, 0, 3, 2), widget("b", "clock", 6, 0, 3, 2)}, false);

        // Hacia el borde derecho: se queda dentro (11 columnas, ancho 3 → x máximo 9... pero b está ahí).
        QTest::mousePress(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 0, 0));
        QTest::mouseMove(canvas.viewport(), cell(canvas, 6, 0));
        QTest::mouseRelease(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 6, 0));

        // Encima de b no cabe: se queda donde estaba el último sitio válido.
        QVERIFY(!rect(canvas.widgets()[0].toObject()).intersects(rect(canvas.widgets()[1].toObject())));
        QVERIFY(rect(canvas.widgets()[0].toObject()).right() < 12);
        QCOMPARE(rect(canvas.widgets()[1].toObject()), QRect(6, 0, 3, 2));
    }

    void dragMovesAndSnapsToTheGrid()
    {
        PageCanvas canvas;

        canvas.resize(700, 500);
        canvas.show();
        canvas.setWidgets(QJsonArray{widget("a", "clock", 0, 0, 3, 2)}, false);

        QSignalSpy modified(&canvas, &PageCanvas::modified);

        QTest::mousePress(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 0, 0));
        QCOMPARE(canvas.selected(), 0);
        QTest::mouseMove(canvas.viewport(), cell(canvas, 5, 3));
        QTest::mouseRelease(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 5, 3));

        QCOMPARE(rect(canvas.widgets()[0].toObject()), QRect(5, 3, 3, 2));
        QCOMPARE(modified.count(), 1);
    }

    void editingAnOptionReachesThePage()
    {
        PagesPage page;
        QJsonObject out;

        page.load(QJsonObject{{"pages", QJsonArray{QJsonObject{{"id", "p"}, {"title", "P"}, {"icon", "P"}, {"widgets", QJsonArray{QJsonObject{{"id", "clock"}, {"type", "clock"}, {"x", 0}, {"y", 0}, {"w", 6}, {"h", 4}, {"options", WidgetCatalog::defaultOptions("clock")}}}}}}}});

        auto *canvas = page.findChild<PageCanvas *>();
        QSignalSpy changed(&page, &SettingsPage::changed);

        canvas->select(0);

        const WidgetCatalog::Info *clock = WidgetCatalog::find("clock");
        QString key;

        for (const WidgetCatalog::Option &option : clock->options)
            if (option.type == "bool")
            {
                key = option.key;
                break;
            }

        const bool before = WidgetCatalog::defaultOptions("clock").value(key).toBool();
        // Es la primera casilla del formulario de opciones del widget.
        QCheckBox *box = nullptr;

        for (QCheckBox *candidate : page.findChildren<QCheckBox *>())
            if (!candidate->property("id").isValid() && candidate->parent() && candidate->parent()->parent() && candidate->text().isEmpty())
            {
                box = candidate;
                break;
            }

        QVERIFY(box);

        box->click();
        QVERIFY(changed.count() >= 1);
        page.store(out);

        QCOMPARE(out.value("pages").toArray()[0].toObject().value("widgets").toArray()[0].toObject().value("options").toObject().value(key).toBool(), !before);
    }

    void pagesPageRoundTripsUntouched()
    {
        PagesPage page;
        QJsonObject config{{"pages", QJsonArray{QJsonObject{{"id", "home"}, {"title", "Home"}, {"icon", "H"}, {"widgets", QJsonArray{widget("clock", "clock", 0, 0, 6, 4)}}, {"idleSec", 30}, {"appearance", "dark"}}, QJsonObject{{"id", "two"}, {"title", "Two"}, {"icon", "2"}, {"widgets", QJsonArray()}, {"upright", true}}}}};
        QJsonObject out;

        page.load(config);
        page.store(out);

        QCOMPARE(out.value("pages").toArray(), config.value("pages").toArray());
    }

    void removeSelected()
    {
        PageCanvas canvas;

        canvas.setWidgets(QJsonArray{widget("a", "clock", 0, 0, 3, 2), widget("b", "clock", 6, 0, 3, 2)}, false);
        canvas.select(0);
        canvas.removeSelected();

        QCOMPARE(canvas.widgets().size(), 1);
        QCOMPARE(canvas.widgets()[0].toObject().value("id").toString(), QStringLiteral("b"));
        QCOMPARE(canvas.selected(), -1);
    }

    void removingAndCopyingPages()
    {
        PagesPage page;
        QJsonObject out;

        page.load(QJsonObject{{"pages", QJsonArray{QJsonObject{{"id", "a"}, {"title", "A"}, {"icon", "a"}, {"widgets", QJsonArray()}}, QJsonObject{{"id", "b"}, {"title", "B"}, {"icon", "b"}, {"widgets", QJsonArray()}}}}});

        const auto click = [&page](const QString &text)
        {
            for (QPushButton *button : page.findChildren<QPushButton *>())
                if (button->text() == text)
                    return button->click();
        };

        click("Copiar");
        page.store(out);
        QCOMPARE(out.value("pages").toArray().size(), 3);
        QCOMPARE(out.value("pages").toArray()[1].toObject().value("id").toString(), QStringLiteral("a-2"));
        QCOMPARE(out.value("pages").toArray()[1].toObject().value("title").toString(), QStringLiteral("A 2"));

        click("−");
        page.store(out);
        QCOMPARE(out.value("pages").toArray().size(), 2);
    }

    void resizeFromTheCornerRespectsTheMinimum()
    {
        PageCanvas canvas;
        const WidgetCatalog::Info *clock = WidgetCatalog::find("clock");

        canvas.resize(700, 500);
        canvas.show();
        canvas.setWidgets(QJsonArray{widget("a", "clock", 0, 0, 4, 3)}, false);

        const QPoint corner = cell(canvas, 4, 3, -5, -5);

        QTest::mousePress(canvas.viewport(), Qt::LeftButton, {}, corner);
        QTest::mouseMove(canvas.viewport(), cell(canvas, 7, 4, 5, 5));
        QTest::mouseRelease(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 7, 4, 5, 5));
        QCOMPARE(rect(canvas.widgets()[0].toObject()), QRect(0, 0, 8, 5));

        // Hacia dentro no baja del mínimo del tipo.
        QTest::mousePress(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 8, 5, -5, -5));
        QTest::mouseMove(canvas.viewport(), cell(canvas, 0, 0, 5, 5));
        QTest::mouseRelease(canvas.viewport(), Qt::LeftButton, {}, cell(canvas, 0, 0, 5, 5));

        const QRect now = rect(canvas.widgets()[0].toObject());

        QCOMPARE(now.width(), clock->minW);
        QCOMPARE(now.height(), clock->minH);
    }

    void uprightPagesHaveSixColumns()
    {
        PageCanvas canvas;

        canvas.setWidgets({}, true);
        QCOMPARE(canvas.cols(), 6);
        canvas.setWidgets({}, false);
        QCOMPARE(canvas.cols(), 12);
    }

    void widgetsKeepTheirExtraFields()
    {
        PageCanvas canvas;
        QJsonObject w = widget("a", "clock", 0, 0, 3, 2);

        w["appearance"] = "glass";
        w["upright"] = QJsonObject{{"x", 0}, {"y", 0}, {"w", 6}, {"h", 2}};
        canvas.setWidgets(QJsonArray{w}, false);
        canvas.select(0);
        canvas.setOptions(0, QJsonObject{{"x", 1}});

        const QJsonObject out = canvas.widgets()[0].toObject();

        QCOMPARE(out.value("appearance").toString(), QStringLiteral("glass"));
        QVERIFY(out.value("upright").isObject());
        QCOMPARE(out.value("options").toObject(), (QJsonObject{{"x", 1}}));
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    TstPhoneboxPages test;

    return QTest::qExec(&test, argc, argv);
}

#include "tst_phonebox_pages.moc"
