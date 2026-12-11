

// own
#include <DisplayPage.hpp>
#include <ImmichClient.hpp>
#include <Texts.hpp>

// qt
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QNetworkReply>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace
{
    using Choices = QList<QPair<QString, QString>>;

    QString section(const char *es, const char *en, const char *fr) { return Texts::txt(es, en, fr); }
} // namespace

DisplayPage::DisplayPage(QWidget *parent)
    : SettingsPage(parent)
    , albumMessage_(new QLabel)
    , city_(new QLineEdit)
    , searchMessage_(new QLabel)
{
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    auto *scroll = new QScrollArea;
    auto *outer = new QVBoxLayout(this);

    outer->setContentsMargins(0, 0, 0, 0);

    const auto group = [&layout](const QString &name)
    {
        auto *box = new QGroupBox(name);
        auto *form = new QFormLayout(box);

        layout->addWidget(box);

        return form;
    };

    QFormLayout *form = group(section("Aspecto", "Look", "Apparence"));

    addField(form, "display", "eInk", Texts::txt("Pantalla de tinta electrónica", "E-ink display", "Écran e-ink"), "bool");
    addField(form, "display", "noShadows", Texts::txt("Sin sombras", "No shadows", "Sans ombres"), "bool");
    addField(form, "display", "widgetFill", Texts::txt("Relleno de los widgets (%)", "Widget fill (%)", "Remplissage des widgets (%)"), "number", {}, 0, 100);
    addField(form, "display", "showSeconds", Texts::txt("Mostrar segundos", "Show seconds", "Afficher les secondes"), "bool");
    addField(form, "display", "weekStart", Texts::txt("La semana empieza el", "Week starts on", "La semaine commence le"), "choice", Choices{{"monday", Texts::txt("Lunes", "Monday", "Lundi")}, {"sunday", Texts::txt("Domingo", "Sunday", "Dimanche")}, {"saturday", Texts::txt("Sábado", "Saturday", "Samedi")}});
    addField(form, "display", "language", Texts::txt("Idioma", "Language", "Langue"), "choice", Choices{{"auto", "Auto"}, {"es", "Español"}, {"en", "English"}, {"fr", "Français"}});
    addField(form, "display", "pageBar", Texts::txt("Indicador de páginas", "Page indicator", "Indicateur de pages"), "choice", Choices{{"dots", Texts::txt("Puntos", "Dots", "Points")}, {"tabs", Texts::txt("Pestañas", "Tabs", "Onglets")}, {"none", Texts::txt("Ninguno", "None", "Aucun")}});
    addField(form, "display", "pageBarSide", Texts::txt("Lado del indicador", "Indicator side", "Côté de l'indicateur"), "choice", Choices{{"bottom", Texts::txt("Abajo", "Bottom", "Bas")}, {"top", Texts::txt("Arriba", "Top", "Haut")}, {"left", Texts::txt("Izquierda", "Left", "Gauche")}, {"right", Texts::txt("Derecha", "Right", "Droite")}});
    addField(form, "display", "tabletRows", Texts::txt("Filas en tabletas", "Rows on tablets", "Lignes sur tablettes"), "bool");
    addField(form, "display", "pixelShift", Texts::txt("Mover los píxeles (anti quemado)", "Pixel shift (burn-in)", "Décalage des pixels"), "bool");
    addField(form, "display", "pixelShiftDistance", Texts::txt("Distancia del movimiento (px)", "Shift distance (px)", "Distance du décalage (px)"), "number", {}, 1, 20);

    form = group(section("Comportamiento", "Behavior", "Comportement"));
    addField(form, "display", "idleReturnSec", Texts::txt("Volver a la primera página tras (s)", "Return to the first page after (s)", "Retour à la première page après (s)"), "number", {}, 0, 86400);
    addField(form, "display", "idleDimMin", Texts::txt("Atenuar tras (min, 0 = nunca)", "Dim after (min, 0 = never)", "Atténuer après (min, 0 = jamais)"), "number", {}, 0, 1440);
    addField(form, "display", "volumeKeys", Texts::txt("Las teclas de volumen controlan el PC", "Volume keys control the PC", "Les touches de volume pilotent le PC"), "bool");
    addField(form, "display", "wakeOnUnlock", Texts::txt("Despertar el PC al desbloquear", "Wake the PC on unlock", "Réveiller le PC au déverrouillage"), "bool");
    addField(form, "display", "lockPhoneWithShortcut", Texts::txt("Bloquear el teléfono con el atajo de bloqueo", "Lock the phone with the lock shortcut", "Verrouiller le téléphone avec le raccourci"), "bool");
    addField(form, "display", "rotationEnabled", Texts::txt("Rotar las páginas solas", "Rotate pages automatically", "Faire défiler les pages"), "bool");
    addField(form, "display", "rotationSec", Texts::txt("Segundos por página", "Seconds per page", "Secondes par page"), "number", {}, 3, 3600);

    form = group(section("Avisos", "Alerts", "Alertes"));
    addField(form, "display", "vibrate", Texts::txt("Vibrar", "Vibrate", "Vibrer"), "bool");
    addField(form, "display", "finishToast", Texts::txt("Aviso al terminar una tarea", "Toast when a task finishes", "Notification en fin de tâche"), "bool");
    addField(form, "display", "finishToastSec", Texts::txt("Duración del aviso (s)", "Toast duration (s)", "Durée de la notification (s)"), "number", {}, 1, 60);
    addField(form, "display", "finishSound", Texts::txt("Sonido al terminar", "Sound on finish", "Son en fin de tâche"), "bool");
    addField(form, "display", "approvalSound", Texts::txt("Sonido al pedir aprobación", "Sound on approval request", "Son à la demande d'approbation"), "bool");
    addField(form, "display", "notifySound", Texts::txt("Sonido en las notificaciones", "Sound on notifications", "Son des notifications"), "bool");
    addField(form, "display", "finishSoundVolume", Texts::txt("Volumen (%)", "Volume (%)", "Volume (%)"), "number", {}, 0, 100);

    form = group(section("Modo noche", "Night mode", "Mode nuit"));
    addField(form, "night", "enabled", Texts::txt("Activar", "Enabled", "Activé"), "bool");
    addField(form, "night", "start", Texts::txt("Empieza (HH:MM)", "Starts (HH:MM)", "Début (HH:MM)"), "text");
    addField(form, "night", "end", Texts::txt("Termina (HH:MM)", "Ends (HH:MM)", "Fin (HH:MM)"), "text");
    addField(form, "night", "brightness", Texts::txt("Brillo (0 a 1)", "Brightness (0 to 1)", "Luminosité (0 à 1)"), "decimal", {}, 0, 1);
    addField(form, "night", "torch", Texts::txt("Linterna", "Torch", "Lampe"), "choice", Choices{{"off", Texts::txt("Apagada", "Off", "Éteinte")}, {"on", Texts::txt("Encendida", "On", "Allumée")}});
    addField(form, "night", "torchMin", Texts::txt("Minutos de linterna", "Torch minutes", "Minutes de lampe"), "number", {}, 1, 120);

    form = group(section("Clima", "Weather", "Météo"));
    addField(form, "weather", "city", Texts::txt("Ciudad", "City", "Ville"), "text");
    addField(form, "weather", "lat", Texts::txt("Latitud", "Latitude", "Latitude"), "decimal", {}, -90, 90);
    addField(form, "weather", "lon", Texts::txt("Longitud", "Longitude", "Longitude"), "decimal", {}, -180, 180);
    addField(form, "weather", "unit", Texts::txt("Unidad", "Unit", "Unité"), "choice", Choices{{"celsius", "°C"}, {"fahrenheit", "°F"}});
    addField(form, "weather", "model", Texts::txt("Modelo (vacío = automático)", "Model (empty = automatic)", "Modèle (vide = auto)"), "text");

    // Buscar la ciudad por su nombre. Solo cuando el usuario lo pide: nada sale a la red por sí solo.
    auto *search = new QPushButton(Texts::txt("Buscar la ciudad escrita", "Look up the city above", "Chercher la ville"));

    form->addRow(search);
    form->addRow(searchMessage_);
    connect(search, &QPushButton::clicked, this, &DisplayPage::searchCity);

    form = group(section("Fotos", "Photos", "Photos"));
    addField(form, "photos", "source", Texts::txt("Origen de las fotos", "Photo source", "Source des photos"), "choice", Choices{{"folder", Texts::txt("Una carpeta de este equipo", "A folder on this computer", "Un dossier de cet ordinateur")}, {"immich", "Immich"}});
    addField(form, "photos", "folder", Texts::txt("Carpeta", "Folder", "Dossier"), "text");
    addField(form, "photos", "subfolders", Texts::txt("Incluir las subcarpetas", "Include subfolders", "Inclure les sous-dossiers"), "bool");
    addField(form, "photos", "immichUrl", Texts::txt("Servidor de Immich (http://192.168.1.10:2283)", "Immich server (http://192.168.1.10:2283)", "Serveur Immich (http://192.168.1.10:2283)"), "text");
    addField(form, "photos", "immichKey", Texts::txt("Clave de API de Immich", "Immich API key", "Clé d'API Immich"), "text");
    addField(form, "photos", "immichAlbum", Texts::txt("Álbum de Immich", "Immich album", "Album Immich"), "choice");

    // Los álbumes se piden solo cuando el usuario lo pide: nada sale a la red por sí solo.
    auto *albums = new QPushButton(Texts::txt("Buscar los álbumes del servidor", "List the server's albums", "Lister les albums du serveur"));

    form->addRow(albums);
    form->addRow(albumMessage_);
    connect(albums, &QPushButton::clicked, this, &DisplayPage::listAlbums);

    layout->addStretch();
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    outer->addWidget(scroll);

    for (const Field &field : fields_)
    {
        if (field.kind == QLatin1String("bool"))
            connect(static_cast<QCheckBox *>(field.editor), &QCheckBox::toggled, this, &SettingsPage::changed);
        else if (field.kind == QLatin1String("choice"))
            connect(static_cast<QComboBox *>(field.editor), &QComboBox::activated, this, &SettingsPage::changed);
        else if (field.kind == QLatin1String("text"))
            connect(static_cast<QLineEdit *>(field.editor), &QLineEdit::textEdited, this, &SettingsPage::changed);
        else
            connect(static_cast<QDoubleSpinBox *>(field.editor), &QDoubleSpinBox::valueChanged, this, &SettingsPage::changed);
    }
}

void DisplayPage::load(const QJsonObject &config)
{
    for (const Field &field : fields_)
    {
        const QJsonValue value = config.value(field.section).toObject().value(field.key);
        const QSignalBlocker blocker(field.editor);

        if (field.kind == QLatin1String("bool"))
            static_cast<QCheckBox *>(field.editor)->setChecked(value.toBool());
        else if (field.kind == QLatin1String("text"))
            static_cast<QLineEdit *>(field.editor)->setText(value.toString());
        else if (field.kind == QLatin1String("choice"))
        {
            auto *box = static_cast<QComboBox *>(field.editor);
            int index = box->findData(value.toString());

            // Un valor que esta versión no ofrece se conserva a la vista.
            if (index < 0 && !value.toString().isEmpty())
            {
                box->addItem(value.toString(), value.toString());
                index = box->findData(value.toString());
            }

            box->setCurrentIndex(index);
        }
        else
            static_cast<QDoubleSpinBox *>(field.editor)->setValue(value.toDouble());
    }

    searchMessage_->clear();
}

void DisplayPage::store(QJsonObject &config) const
{
    QHash<QString, QJsonObject> sections;

    for (const Field &field : fields_)
    {
        if (!sections.contains(field.section))
            sections[field.section] = config.value(field.section).toObject();

        QJsonValue value;

        if (field.kind == QLatin1String("bool"))
            value = static_cast<QCheckBox *>(field.editor)->isChecked();
        else if (field.kind == QLatin1String("text"))
            value = static_cast<QLineEdit *>(field.editor)->text().trimmed();
        else if (field.kind == QLatin1String("choice"))
            value = static_cast<QComboBox *>(field.editor)->currentData().toString();
        else if (field.kind == QLatin1String("number"))
            value = static_cast<QDoubleSpinBox *>(field.editor)->value();
        else
            value = static_cast<QDoubleSpinBox *>(field.editor)->value();

        sections[field.section][field.key] = value;
    }

    for (auto it = sections.begin(); it != sections.end(); ++it)
        config[it.key()] = it.value();
}

QString DisplayPage::title() const { return Texts::txt("Pantalla", "Display", "Écran"); }

void DisplayPage::addField(QFormLayout *form, const QString &sectionName, const QString &key, const QString &label, const QString &kind, const QList<QPair<QString, QString>> &choices, double min, double max)
{
    Field field;

    field.section = sectionName;
    field.key = key;
    field.kind = kind;

    if (kind == QLatin1String("bool"))
    {
        field.editor = new QCheckBox;
    }
    else if (kind == QLatin1String("choice"))
    {
        auto *box = new QComboBox;

        for (const auto &choice : choices)
            box->addItem(choice.second, choice.first);

        field.editor = box;
    }
    else if (kind == QLatin1String("text"))
    {
        field.editor = new QLineEdit;
    }
    else
    {
        auto *box = new QDoubleSpinBox;
        const bool whole = kind == QLatin1String("number");

        box->setDecimals(whole ? 0 : 4);
        box->setRange(min, max);
        box->setSingleStep(whole ? 1 : 0.01);
        field.editor = box;
    }

    // La ciudad del formulario es la misma que la de la búsqueda.
    if (sectionName == QLatin1String("weather") && key == QLatin1String("city"))
        city_ = static_cast<QLineEdit *>(field.editor);

    form->addRow(label, field.editor);
    fields_.append(field);
}

void DisplayPage::listAlbums()
{
    QString url;
    QString key;
    QComboBox *box = nullptr;

    for (const Field &field : fields_)
    {
        if (field.section != QLatin1String("photos"))
            continue;

        if (field.key == QLatin1String("immichUrl"))
            url = static_cast<QLineEdit *>(field.editor)->text();
        else if (field.key == QLatin1String("immichKey"))
            key = static_cast<QLineEdit *>(field.editor)->text().trimmed();
        else if (field.key == QLatin1String("immichAlbum"))
            box = static_cast<QComboBox *>(field.editor);
    }

    const QUrl server = ImmichClient::parseServer(url);

    if (server.isEmpty())
    {
        albumMessage_->setText(Texts::txt("Escribe la dirección del servidor, como http://192.168.1.10:2283.", "Enter the server address, like http://192.168.1.10:2283.", "Saisissez l'adresse du serveur, comme http://192.168.1.10:2283."));

        return;
    }

    if (key.isEmpty() || box == nullptr)
    {
        albumMessage_->setText(Texts::txt("Escribe la clave de API.", "Enter an API key.", "Saisissez la clé d'API."));

        return;
    }

    albumMessage_->setText(Texts::txt("Buscando…", "Searching…", "Recherche…"));

    auto *client = new ImmichClient(network_, server, key);

    client->albums([this, client, box](QList<ImmichClient::Album> albums, QString error)
                   {
                       delete client;

                       if (!error.isEmpty())
                       {
                           albumMessage_->setText(error);

                           return;
                       }

                       const QString current = box->currentData().toString();

                       box->clear();

                       for (const ImmichClient::Album &album : albums)
                           box->addItem(QStringLiteral("%1 (%2)").arg(album.name).arg(album.count), album.id);

                       box->setCurrentIndex(qMax(0, box->findData(current)));
                       albumMessage_->setText(Texts::txt("%1 álbumes.", "%1 albums.", "%1 albums.").arg(albums.size()));
                       emit changed();
                   });
}

void DisplayPage::searchCity()
{
    const QString name = city_->text().trimmed();

    if (name.isEmpty())
        return;

    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery query;

    query.addQueryItem(QStringLiteral("name"), name);
    query.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
    url.setQuery(query);
    searchMessage_->setText(Texts::txt("Buscando…", "Searching…", "Recherche…"));

    QNetworkReply *reply = network_.get(QNetworkRequest(url));

    connect(reply, &QNetworkReply::finished, this, [this, reply]
            {
                reply->deleteLater();

                const QJsonArray results = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("results")).toArray();

                if (reply->error() != QNetworkReply::NoError || results.isEmpty())
                {
                    searchMessage_->setText(Texts::txt("No se encontró la ciudad.", "City not found.", "Ville introuvable."));

                    return;
                }

                const QJsonObject best = results.first().toObject();

                for (const Field &field : fields_)
                {
                    if (field.section != QLatin1String("weather"))
                        continue;

                    if (field.key == QLatin1String("lat"))
                        static_cast<QDoubleSpinBox *>(field.editor)->setValue(best.value(QStringLiteral("latitude")).toDouble());
                    else if (field.key == QLatin1String("lon"))
                        static_cast<QDoubleSpinBox *>(field.editor)->setValue(best.value(QStringLiteral("longitude")).toDouble());
                }

                city_->setText(best.value(QStringLiteral("name")).toString());
                searchMessage_->setText(QStringLiteral("%1, %2").arg(best.value(QStringLiteral("name")).toString(), best.value(QStringLiteral("country")).toString()));
                emit changed();
            });
}
