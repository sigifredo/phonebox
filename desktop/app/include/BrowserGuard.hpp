

#ifndef BROWSERGUARD_HPP
#define BROWSERGUARD_HPP

// qt
#include <QString>

/**
 * @brief Mantiene a otros sitios web fuera de la API local.
 *
 * Un navegador no manda `Origin` en un GET entre sitios (una etiqueta `<img>`, un enlace), así que un GET con efecto, como
 * ejecutar un atajo, lo podría disparar cualquier página. Los navegadores modernos sí mandan `Sec-Fetch-Site`; el proxy USB del
 * teléfono y las herramientas de línea de comandos no.
 */
class BrowserGuard
{
public:
    BrowserGuard() = delete;

    /// @brief true para una petición que otro sitio (u otro puerto de este equipo) hizo desde un navegador.
    static bool isForeign(const QString &secFetchSite, const QString &secFetchMode, const QString &method, const QString &path);
};

#endif
