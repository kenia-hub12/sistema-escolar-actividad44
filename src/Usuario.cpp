#include "Usuario.h"
#include "HTTP.h"

#include <utility>

using namespace std;

Usuario::Usuario(const string& nombre, const string& usuario,
                 const string& contrasena, const string& rol)
    : nombre(nombre), usuario(usuario), contrasena(contrasena), rol(rol) {}
const string& Usuario::getNombre() const { return nombre; }
const string& Usuario::getUsuario() const { return usuario; }
const string& Usuario::getContrasena() const { return contrasena; }
const string& Usuario::getRol() const { return rol; }
bool Usuario::esValido() const {
    return !nombre.empty() && !usuario.empty() && !contrasena.empty() && !rol.empty();
}
vector<string> Usuario::camposEspecificos() const { return vector<string>(5); }
string Usuario::aJSON() const {
    return "{" + HTTP::jsonTexto("nombre", nombre) + "," +
           HTTP::jsonTexto("usuario", usuario) + "," +
           HTTP::jsonTexto("rol", rol) + "}";
}

Alumno::Alumno(const string& nombre, const string& usuario, const string& contrasena,
               const string& matricula, const string& carrera)
    : Usuario(nombre, usuario, contrasena, "alumno"), matricula(matricula), carrera(carrera) {}
const string& Alumno::getMatricula() const { return matricula; }
const string& Alumno::getCarrera() const { return carrera; }
vector<string> Alumno::camposEspecificos() const { return {matricula, carrera, "", "", ""}; }
string Alumno::obtenerMenu() const {
    return "[Menú Alumno]\n1. Ver calificaciones\n2. Ver materias\n3. Ver horario";
}
string Alumno::aJSON() const {
    string json = Usuario::aJSON(); json.pop_back();
    return json + "," + HTTP::jsonTexto("matricula", matricula) + "," +
           HTTP::jsonTexto("carrera", carrera) + "}";
}

Maestro::Maestro(const string& nombre, const string& usuario, const string& contrasena,
                 const string& especialidad, const string& numeroEmpleado)
    : Usuario(nombre, usuario, contrasena, "maestro"),
      especialidad(especialidad), numeroEmpleado(numeroEmpleado) {}
const string& Maestro::getEspecialidad() const { return especialidad; }
const string& Maestro::getNumeroEmpleado() const { return numeroEmpleado; }
vector<string> Maestro::camposEspecificos() const { return {"", "", especialidad, numeroEmpleado, ""}; }
string Maestro::obtenerMenu() const {
    return "[Menú Maestro]\n1. Ver mis materias\n2. Registrar calificaciones\n3. Ver lista de alumnos";
}
string Maestro::aJSON() const {
    string json = Usuario::aJSON(); json.pop_back();
    return json + "," + HTTP::jsonTexto("especialidad", especialidad) + "," +
           HTTP::jsonTexto("numeroEmpleado", numeroEmpleado) + "}";
}

Administrador::Administrador(const string& nombre, const string& usuario,
                             const string& contrasena, const string& departamento)
    : Usuario(nombre, usuario, contrasena, "admin"), departamento(departamento) {}
const string& Administrador::getDepartamento() const { return departamento; }
vector<string> Administrador::camposEspecificos() const { return {"", "", "", "", departamento}; }
string Administrador::obtenerMenu() const {
    return "[Menú Administrador]\n1. Gestionar usuarios\n2. Ver reportes\n3. Configuración del sistema";
}
string Administrador::aJSON() const {
    string json = Usuario::aJSON(); json.pop_back();
    return json + "," + HTTP::jsonTexto("departamento", departamento) + "}";
}
