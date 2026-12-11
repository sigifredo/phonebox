

#ifndef SLEEPTIMER_HPP
#define SLEEPTIMER_HPP

// own
#include <AppAudio.hpp>

// qt
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QTimer>

/**
 * @brief El temporizador de sueño de la música: a la hora fijada baja poco a poco el volumen del reproductor (los últimos 30 s) y lo pausa.
 *
 * Al terminar, o al cancelarlo, devuelve el volumen que tenía la app.
 */
class SleepTimer : public QObject
{
    Q_OBJECT

public:
    static constexpr qint64 FadeMs = 30000;

    /// @brief El volumen (0 a 1) que toca a @p remainingMs del final: 1 hasta los últimos 30 s y de ahí baja a 0.
    static double fadeFactor(qint64 remainingMs);

    /// @brief El único temporizador del agente (se crea en el primer uso, en el hilo principal).
    static SleepTimer &instance();

    /// @brief Los temporizadores como los ve el teléfono: `[{id, at}]` con `at` en milisegundos desde 1970.
    QJsonArray json() const;

    /// @brief Fija el temporizador de @p player a @p minutes (1 a 360); 0 o menos lo cancela.
    void set(const QString &player, int minutes);

private:
    struct Fade
    {
        int applied = 0;
        int original = 0;
    };

    QHash<QString, qint64> deadlines_;
    QHash<QString, QHash<int, Fade>> fades_;
    QTimer timer_;

    explicit SleepTimer(QObject *parent = nullptr);

    void restore(const QString &player);

private slots:
    void tick();
};

#endif
