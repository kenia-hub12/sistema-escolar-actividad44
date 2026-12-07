#pragma once

#include <string>
#include <vector>

/**
 * @file Usuario.h
 * @brief Declares the polymorphic school-account model hierarchy.
 */

/**
 * @class Usuario
 * @brief Abstract base class for accounts shared by all system roles.
 *
 * Stores common identity fields and exposes virtual methods so role-specific
 * subclasses can provide menu text, additional fields, and JSON output.
 */
class Usuario {
private:
    std::string nombre;
    std::string usuario;
    std::string contrasena;
    std::string rol;

protected:
    Usuario(const std::string& nombre, const std::string& usuario,
            const std::string& contrasena, const std::string& rol);

public:
    virtual ~Usuario() = default;
    /** @brief Returns the account's display name. */
    const std::string& getNombre() const;
    /** @brief Returns the unique login name. */
    const std::string& getUsuario() const;
    /** @brief Returns the stored password value used by this academic version. */
    const std::string& getContrasena() const;
    /** @brief Returns the account role. */
    const std::string& getRol() const;
    /** @brief Checks that all common required fields are non-empty. */
    bool esValido() const;
    virtual std::vector<std::string> camposEspecificos() const;
    /** @brief Returns the menu associated with the concrete role. */
    virtual std::string obtenerMenu() const = 0;
    /** @brief Serializes public account fields as a JSON object. */
    virtual std::string aJSON() const;
};

/**
 * @class Alumno
 * @brief Student account with an optional enrollment number and program.
 */
class Alumno : public Usuario {
private:
    std::string matricula;
    std::string carrera;
public:
    Alumno(const std::string& nombre, const std::string& usuario,
           const std::string& contrasena, const std::string& matricula = "",
           const std::string& carrera = "");
    const std::string& getMatricula() const;
    const std::string& getCarrera() const;
    std::vector<std::string> camposEspecificos() const override;
    std::string obtenerMenu() const override;
    std::string aJSON() const override;
};

/**
 * @class Maestro
 * @brief Teacher account with specialization and employee-number fields.
 */
class Maestro : public Usuario {
private:
    std::string especialidad;
    std::string numeroEmpleado;
public:
    Maestro(const std::string& nombre, const std::string& usuario,
            const std::string& contrasena, const std::string& especialidad = "",
            const std::string& numeroEmpleado = "");
    const std::string& getEspecialidad() const;
    const std::string& getNumeroEmpleado() const;
    std::vector<std::string> camposEspecificos() const override;
    std::string obtenerMenu() const override;
    std::string aJSON() const override;
};

/**
 * @class Administrador
 * @brief Administrator account with an optional department field.
 */
class Administrador : public Usuario {
private:
    std::string departamento;
public:
    Administrador(const std::string& nombre, const std::string& usuario,
                  const std::string& contrasena, const std::string& departamento = "");
    const std::string& getDepartamento() const;
    std::vector<std::string> camposEspecificos() const override;
    std::string obtenerMenu() const override;
    std::string aJSON() const override;
};
