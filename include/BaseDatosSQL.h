#pragma once

#include "Usuario.h"
#include <sqlite3.h>
#include <memory>
#include <string>
#include <vector>

/**
 * @file BaseDatosSQL.h
 * @brief Declares the SQLite adapter for school user records.
 */

/**
 * @class BaseDatosSQL
 * @brief Owns the SQLite connection and provides user persistence operations.
 *
 * SQL statements use bound parameters. The class is non-copyable because it
 * manages a single native SQLite connection.
 */
class BaseDatosSQL {
private:
    sqlite3* db;
    std::string rutaArchivo;
    bool conectada;

    bool preparar(const char* sql, sqlite3_stmt*& stmt) const;
    static bool columnaExiste(sqlite3* conexion, const std::string& columna);
    bool agregarColumnaSiFalta(const std::string& columna);
    static void enlazarTexto(sqlite3_stmt* stmt, int indice,
                             const std::string& valor);

public:
    /** @brief Creates an adapter for the database file at @p ruta. */
    explicit BaseDatosSQL(const std::string& ruta);
    /** @brief Closes the database connection if it is open. */
    ~BaseDatosSQL();
    BaseDatosSQL(const BaseDatosSQL&) = delete;
    BaseDatosSQL& operator=(const BaseDatosSQL&) = delete;

    /** @brief Opens SQLite and ensures the compatible user schema exists. */
    bool conectar();
    /** @brief Closes the current SQLite connection. */
    void desconectar();
    /** @brief Checks whether a login name already exists. */
    bool existeUsuario(const std::string& usuario) const;
    /** @brief Inserts a valid user record. */
    bool guardarUsuario(const Usuario& usuario);
    /** @brief Updates the stored fields for an existing user. */
    bool actualizarUsuario(const Usuario& usuario);
    /** @brief Changes the role assigned to an existing login name. */
    bool actualizarRol(const std::string& usuario, const std::string& rol);
    /** @brief Deletes the record identified by its login name. */
    bool eliminarUsuario(const std::string& usuario);
    /** @brief Loads one account as the matching derived domain object. */
    std::unique_ptr<Usuario> buscarUsuario(const std::string& usuario) const;
    /** @brief Loads all recognized accounts ordered by login name. */
    std::vector<std::unique_ptr<Usuario>> listarUsuarios() const;
};
