

#ifndef TEXTS_HPP
#define TEXTS_HPP

// qt
#include <QString>

/**
 * @brief Los textos de la interfaz del agente, en español, inglés y francés: se elige el idioma del sistema (inglés si es otro).
 */
class Texts
{
public:
    Texts() = delete;

    /// @brief El texto en el idioma del sistema.
    static QString txt(const char *es, const char *en, const char *fr);
};

#endif
