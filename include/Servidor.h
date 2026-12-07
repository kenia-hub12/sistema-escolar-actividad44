#pragma once

#include "BaseDatosSQL.h"
#include "Platform.h"
#include "RepositorioArchivos.h"
#include "Router.h"
#include "Sesiones.h"
#include "Usuario.h"
#include <memory>
#include <string>

/**
 * @file Servidor.h
 * @brief Declares the TCP/HTTP server coordinator.
 */

/**
 * @class Servidor
 * @brief Accepts client connections and coordinates HTTP, API, and static files.
 *
 * The server owns long-lived persistence, session, routing, and file services;
 * request-specific API work is delegated to `ControladorAPI`.
 */
class Servidor {
private:
    int puerto;
    socket_t socketServidor;
    std::string carpetaPublic;
    BaseDatosSQL baseDatos;
    RepositorioArchivos repositorioArchivos;
    GestorSesiones gestorSesiones;
    Router router;
    bool activo;

    bool crearSocket();
    void enviar(socket_t cliente, const std::string& datos) const;
    void responder(socket_t cliente, int codigo, const std::string& mime,
                   const std::string& cuerpo) const;
    std::string servirArchivo(const std::string& ruta) const;
    void atenderCliente(socket_t cliente);


public:
    /**
     * @brief Configures the listener and application services.
     * @param puerto TCP port to listen on.
     * @param carpetaPublic Directory containing browser assets.
     * @param rutaBD Path to the SQLite database file.
     */
    Servidor(int puerto, const std::string& carpetaPublic,
             const std::string& rutaBD);
    /** @brief Stops the listener and closes the database connection. */
    ~Servidor();
    Servidor(const Servidor&) = delete;
    Servidor& operator=(const Servidor&) = delete;
    /** @brief Opens required resources and runs the accept/request loop. */
    void ejecutar();
    /** @brief Marks the server stopped and releases owned resources. */
    void detener();
};
