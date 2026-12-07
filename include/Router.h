#pragma once

#include <map>
#include <set>
#include <string>

/**
 * @file Router.h
 * @brief Declares role-based authorization for API routes.
 */

/**
 * @class Router
 * @brief Stores and evaluates the allowed role for each route and method.
 *
 * Unlisted route/method combinations are rejected by default.
 */
class Router {
private:
    std::map<std::pair<std::string, std::string>, std::set<std::string>> permisos;
    void cargarPermisos();
public:
    /** @brief Loads the application's route-permission table. */
    Router();
    /**
     * @brief Checks whether a role may call a method on a route.
     * @param ruta Normalized API path.
     * @param metodo HTTP method.
     * @param rol Authenticated role name.
     * @return `true` only when an explicit rule permits the request.
     */
    bool autorizado(const std::string& ruta, const std::string& metodo,
                    const std::string& rol) const;
};
