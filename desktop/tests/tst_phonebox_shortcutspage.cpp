

// own
#include <ShortcutsPage.hpp>

// qt
#include <QApplication>
#include <QJsonArray>
#include <QTest>

class TstPhoneboxShortcutsPage : public QObject
{
    Q_OBJECT

private:
    static QPushButton *button(QWidget *page, const QString &text)
    {
        for (QPushButton *candidate : page->findChildren<QPushButton *>())
            if (candidate->text() == text)
                return candidate;

        return nullptr;
    }

    static QJsonObject config()
    {
        return QJsonObject{{"shortcuts", QJsonArray{QJsonObject{{"id", "a"}, {"label", "Alfa"}, {"icon", "A"}, {"color", "#112233"}, {"cmd", "true"}, {"longPress", "b"}}, QJsonObject{{"id", "b"}, {"label", "Beta"}, {"cmd", "builtin:keys"}, {"args", "ctrl+b"}}, QJsonObject{{"id", "c"}, {"label", "Gama"}, {"cmd", "builtin:cycle"}, {"cycle", QJsonArray{"a", "b"}}}}}};
    }

private slots:
    void addCopyMoveAndRemove()
    {
        ShortcutsPage page;
        QJsonObject out;
        bool changed = false;

        connect(&page, &ShortcutsPage::changed, this, [&] { changed = true; });
        page.load(config());

        button(&page, "+")->click();
        QVERIFY(changed);
        page.store(out);
        QCOMPARE(out.value("shortcuts").toArray().size(), 4);
        QCOMPARE(out.value("shortcuts").toArray().last().toObject().value("id").toString(), QStringLiteral("atajo-nuevo"));

        // El nuevo está seleccionado: subirlo lo deja antes del tercero.
        button(&page, "↑")->click();
        page.store(out);
        QCOMPARE(out.value("shortcuts").toArray()[2].toObject().value("id").toString(), QStringLiteral("atajo-nuevo"));
        QCOMPARE(out.value("shortcuts").toArray()[3].toObject().value("id").toString(), QStringLiteral("c"));

        button(&page, "−")->click();
        page.store(out);
        QCOMPARE(out.value("shortcuts").toArray().size(), 3);
    }

    void copiesGetAFreshIdAndName()
    {
        ShortcutsPage page;
        QJsonObject out;

        page.load(config());
        button(&page, "Copiar") ? button(&page, "Copiar")->click() : button(&page, "Copy")->click();
        page.store(out);

        const QJsonArray saved = out.value("shortcuts").toArray();

        QCOMPARE(saved.size(), 4);
        QVERIFY(saved[1].toObject().value("id").toString() != QStringLiteral("a"));
        QCOMPARE(saved[1].toObject().value("label").toString(), QStringLiteral("Alfa 2"));
    }

    void idsAreUniqueSlugs()
    {
        QCOMPARE(ShortcutsPage::uniqueId("Mi atajo", {}), QStringLiteral("mi-atajo"));
        QCOMPARE(ShortcutsPage::uniqueId("Mi atajo", {"mi-atajo"}), QStringLiteral("mi-atajo-2"));
        QCOMPARE(ShortcutsPage::uniqueId("Mi atajo", {"mi-atajo", "mi-atajo-2"}), QStringLiteral("mi-atajo-3"));
        QCOMPARE(ShortcutsPage::uniqueId("!!!", {}), QStringLiteral("atajo"));
    }

    void loadAndStoreKeepEverythingTheFormDoesNotEdit()
    {
        ShortcutsPage page;
        QJsonObject out;

        page.load(config());
        page.store(out);

        // Sin tocar nada, lo que sale es lo que entró (incluidos los campos que la página no conoce, como `cycle`).
        QCOMPARE(out.value("shortcuts").toArray(), config().value("shortcuts").toArray());
    }

    void removingATargetClearsTheLongPress()
    {
        ShortcutsPage page;
        QJsonObject out;

        page.load(config());

        // Selecciona "Beta" (b) con la lista y bórralo.
        auto *list = page.findChild<QListWidget *>();

        list->setCurrentRow(1);
        button(&page, "−")->click();
        page.store(out);

        const QJsonArray saved = out.value("shortcuts").toArray();

        QCOMPARE(saved.size(), 2);
        QVERIFY(!saved[0].toObject().contains("longPress"));
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    TstPhoneboxShortcutsPage test;

    return QTest::qExec(&test, argc, argv);
}

#include "tst_phonebox_shortcutspage.moc"
