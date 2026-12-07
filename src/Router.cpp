#include "Router.h"

#include <initializer_list>
#include <utility>

using namespace std;

Router::Router() { cargarPermisos(); }

void Router::cargarPermisos() {
    auto agregar = [this](const string& ruta, const string& metodo,
                          initializer_list<string> roles) {
        permisos[{ruta, metodo}] = set<string>(roles);
    };
    agregar("/api/perfil", "GET", {"admin", "maestro", "alumno"});
    agregar("/api/eliminarUsuario", "DELETE", {"admin"});
    agregar("/api/calificaciones", "GET", {"admin", "maestro", "alumno"});
    agregar("/api/calificaciones", "POST", {"admin", "maestro"});
    agregar("/api/menus", "GET", {"admin"});
    agregar("/api/usuarios", "GET", {"admin"});
    agregar("/api/usuarios", "POST", {"admin"});
    agregar("/api/usuarios", "PUT", {"admin"});
    agregar("/api/usuarios", "DELETE", {"admin"});
    agregar("/api/archivos", "GET", {"admin", "maestro", "alumno"});
    agregar("/api/subir", "POST", {"admin", "maestro"});
    agregar("/api/alumnos", "GET", {"admin", "maestro"});
    agregar("/api/alumnos", "POST", {"admin"});
}

bool Router::autorizado(const string& ruta, const string& metodo,
                        const string& rol) const {
    const string rolCanonico = rol == "administrador" ? "admin" : rol;
    const auto regla = permisos.find({ruta, metodo});
    if (regla != permisos.end()) return regla->second.count(rolCanonico) > 0;
    const string prefijoUsuarios = "/api/usuarios/";
    if (ruta.rfind(prefijoUsuarios, 0) == 0) {
        const string resto = ruta.substr(prefijoUsuarios.size());
        const size_t separador = resto.find('/');
        if (separador == string::npos)
            return rolCanonico == "admin" &&
                   (metodo == "GET" || metodo == "PUT" || metodo == "DELETE");
        if (resto.substr(separador) == "/rol") return rolCanonico == "admin" && metodo == "PUT";
    }
    const string prefijoAlumnos = "/api/alumnos/";
    if (ruta.rfind(prefijoAlumnos, 0) == 0 &&
        ruta.find('/', prefijoAlumnos.size()) == string::npos) {
        if (metodo == "GET") return rolCanonico == "admin" || rolCanonico == "maestro";
        return rolCanonico == "admin" && (metodo == "PUT" || metodo == "DELETE");
    }
    return false;
}
