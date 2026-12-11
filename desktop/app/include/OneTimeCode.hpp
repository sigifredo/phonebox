

#ifndef ONETIMECODE_HPP
#define ONETIMECODE_HPP

// qt
#include <QString>

/**
 * @brief Busca el código de acceso de un mensaje («Tu código es 482913») para poder copiarlo.
 *
 * Solo responde cuando está seguro: un único código plausible con una palabra clave cerca y en la misma línea. Dos códigos, ninguna palabra
 * clave, un teléfono o una fecha dan «nada», porque una copia equivocada pisaría lo que el usuario tenía copiado.
 */
class OneTimeCode
{
public:
    /// @brief Lo que encontró la búsqueda: el código, o nada con @p ambiguous que distingue «dos o más candidatos» de «ninguno».
    struct Search
    {
        bool ambiguous = false;
        QString code;
    };

    OneTimeCode() = delete;

    /// @brief Los dígitos del código (sin separadores) si hay exactamente uno, o vacío.
    static QString find(const QString &text);

    /// @brief El texto en minúsculas y sin los acentos griegos, con un carácter por cada uno del original.
    static QString fold(const QString &text);

    static Search search(const QString &text);
};

#endif
