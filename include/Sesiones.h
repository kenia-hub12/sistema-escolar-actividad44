#pragma once

#include <ctime>
#include <string>
#include <unordered_map>

/**
 * @file Sesiones.h
 * @brief Declares in-memory session state and its lifecycle manager.
 */

/**
 * @struct Sesion
 * @brief Authenticated identity and timestamps associated with a session ID.
 */
struct Sesion {
    std::string usuario;
    std::string rol;
    std::time_t creada = 0;
    std::time_t ultimaActividad = 0;
    std::time_t expira = 0;
};

/**
 * @class GestorSesiones
 * @brief Creates, validates, refreshes, and removes in-memory sessions.
 *
 * Session IDs are generated from operating-system randomness. A session may
 * expire by absolute age or by inactivity; entries are lost at process exit.
 */
class GestorSesiones {
private:
    std::unordered_map<std::string, Sesion> sesiones;
    static std::string generarSessionId();
public:
    /** Maximum absolute session lifetime in seconds (one hour). */
    static constexpr std::time_t DURACION_SESION = 3600;
    /** Maximum idle period before a session expires (30 minutes). */
    static constexpr std::time_t DURACION_INACTIVIDAD = 1800;
    /** @brief Creates a unique session for the given user and role. */
    std::string crear(const std::string& usuario, const std::string& rol);
    /**
     * @brief Validates a session, refreshes activity, and copies its state.
     * @param id Session ID read from the `sessionId` cookie.
     * @param[out] salida Receives the authenticated session when valid.
     * @return `true` when the session exists and has not expired.
     */
    bool validar(const std::string& id, Sesion& salida);
    /** @brief Invalidates the session identified by @p id. */
    void eliminar(const std::string& id);
};
