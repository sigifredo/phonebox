

// own
#include <BrowserGuard.hpp>
#include <Lan.hpp>

bool BrowserGuard::isForeign(const QString &secFetchSite, const QString &secFetchMode, const QString &method, const QString &path)
{
    // Mismo origen, una dirección escrita a mano ("none") o ningún navegador.
    if (secFetchSite != QLatin1String("cross-site") && secFetchSite != QLatin1String("same-site"))
        return false;

    // Seguir un enlace a la página de ajustes solo la muestra.
    const bool pageNavigation = secFetchMode == QLatin1String("navigate") && method == QLatin1String("GET") && !Lan::underPath(path, QStringLiteral("/api"));

    return !pageNavigation;
}
