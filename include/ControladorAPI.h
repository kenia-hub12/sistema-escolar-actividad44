#pragma once

#include "BaseDatosSQL.h"
#include "RepositorioArchivos.h"
#include "Router.h"
#include "Sesiones.h"
#include "Usuario.h"
#include <memory>
#include <string>

/**
 * @file ControladorAPI.h
 * @brief Declares the HTTP API application controller.
 */

/**
 * @class ControladorAPI
 * @brief Implements authentication, API handlers, and authenticated downloads.
 *
 * It borrows references to persistence, file storage, sessions, and the router;
 * their owner is the long-lived `Servidor` instance.
 */
class ControladorAPI {
private:
    BaseDatosSQL& baseDatos;
    RepositorioArchivos& repositorioArchivos;
    GestorSesiones& gestorSesiones;
    const Router& router;

    std::unique_ptr<Usuario> crearUsuario(const std::string& nombre,
                                          const std::string& usuario,
                                          const std::string& contrasena,
                                          const std::string& rol,
                                          const std::string& json) const;
public:
    /** @brief Connects the controller to its shared application services. */
    ControladorAPI(BaseDatosSQL& baseDatos, RepositorioArchivos& repositorioArchivos,
                   GestorSesiones& gestorSesiones, const Router& router);
    /**
     * @brief Dispatches an API request and builds its HTTP response.
     * @param ruta Normalized request path.
     * @param metodo HTTP method.
     * @param cuerpo Request body, when present.
     * @param peticion Complete request text, used for headers and cookies.
     * @return Serialized HTTP response.
     */
    std::string manejarAPI(const std::string& ruta, const std::string& metodo,
                           const std::string& cuerpo, const std::string& peticion);
    /**
     * @brief Validates a file ID and creates an authenticated download response.
     * @param ruta Download route in the form `/archivo/{id}`.
     * @return Serialized HTTP response containing the file or an error.
     */
    std::string servirDescarga(const std::string& ruta) const;
};
