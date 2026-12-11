

#ifndef PAIRREQUESTDIALOG_HPP
#define PAIRREQUESTDIALOG_HPP

// own
#include <PairRequests.hpp>

// qt
#include <QDialog>

/**
 * @brief El aviso de un teléfono que pide emparejarse: su nombre y el número de seis dígitos que también muestra el teléfono. Aceptar o rechazar
 * depende de que los dos números coincidan.
 */
class PairRequestDialog : public QDialog
{
    Q_OBJECT

public:
    PairRequestDialog(PairRequests &requests, const PairRequests::Pending &pending, QWidget *parent = nullptr);

    /// @brief El número con un espacio en medio ("123 456") para leerlo mejor.
    static QString spaced(const QString &code);

private:
    QString id_;
    PairRequests &requests_;
};

#endif
