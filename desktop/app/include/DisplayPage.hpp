

#ifndef DISPLAYPAGE_HPP
#define DISPLAYPAGE_HPP

// own
#include <SettingsPage.hpp>

// qt
#include <QJsonValue>
#include <QList>
#include <QNetworkAccessManager>
#include <QString>
#include <QStringList>

class QLabel;
class QLineEdit;
class QWidget;

/**
 * @brief Pantalla: cómo se ve y se comporta el panel (`display`), el modo noche (`night`) y el clima (`weather`) y el origen de las fotos (`photos`).
 *
 * Los campos salen de una tabla; lo que la sección tiene y aquí no se edita (por ejemplo `wallpaper`) se conserva al guardar.
 */
class DisplayPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit DisplayPage(QWidget *parent = nullptr);

    void load(const QJsonObject &config) override;
    void store(QJsonObject &config) const override;
    QString title() const override;

private:
    /// @brief Un campo editable de una sección.
    struct Field
    {
        QString section;
        QString key;
        QWidget *editor = nullptr;
        QString kind;
    };

    QLabel *albumMessage_;
    QLineEdit *city_;
    QList<Field> fields_;
    QNetworkAccessManager network_;
    QLabel *searchMessage_;

    void addField(class QFormLayout *form, const QString &section, const QString &key, const QString &label, const QString &kind, const QList<QPair<QString, QString>> &choices = {}, double min = 0, double max = 0);

private slots:
    void listAlbums();
    void searchCity();
};

#endif
