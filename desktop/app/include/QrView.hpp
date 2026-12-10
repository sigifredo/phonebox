

#ifndef QRVIEW_HPP
#define QRVIEW_HPP

// own
#include <QrCode.hpp>

// qt
#include <QWidget>

/**
 * @brief Dibuja un código QR en negro sobre blanco con su margen de silencio.
 */
class QrView : public QWidget
{
    Q_OBJECT

public:
    explicit QrView(QWidget *parent = nullptr);

    /// @brief Codifica y muestra @p text; con un texto vacío o que no cabe, no dibuja nada.
    void setText(const QString &text);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QrCode code_ = QrCode::encode(QString());
};

#endif
