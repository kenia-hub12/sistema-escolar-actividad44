#include "ControladorAPI.h"
#include "AppConfig.h"
#include "HTTP.h"
#include "Sesiones.h"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

using namespace std;
using namespace HTTP;

ControladorAPI::ControladorAPI(BaseDatosSQL& baseDatos,
                               RepositorioArchivos& repositorioArchivos,
                               GestorSesiones& gestorSesiones, const Router& router)
    : baseDatos(baseDatos), repositorioArchivos(repositorioArchivos),
      gestorSesiones(gestorSesiones), router(router) {}

unique_ptr<Usuario> ControladorAPI::crearUsuario(const string& nombre,
                                           const string& usuario,
                                           const string& contrasena,
                                           const string& rol,
                                           const string& json) const {
    if (rol == "alumno") {
        string matricula, carrera;
        extraerTextoJSON(json, "matricula", matricula);
        extraerTextoJSON(json, "carrera", carrera);
        return make_unique<Alumno>(nombre, usuario, contrasena, matricula, carrera);
    }
    if (rol == "maestro") {
        string especialidad, numeroEmpleado;
        extraerTextoJSON(json, "especialidad", especialidad);
        extraerTextoJSON(json, "numeroEmpleado", numeroEmpleado);
        return make_unique<Maestro>(nombre, usuario, contrasena,
                                   especialidad, numeroEmpleado);
    }
    if (rol == "admin" || rol == "administrador") {
        string departamento;
        extraerTextoJSON(json, "departamento", departamento);
        return make_unique<Administrador>(nombre, usuario, contrasena, departamento);
    }
    return nullptr;
}

string ControladorAPI::manejarAPI(const string& ruta, const string& metodo,
                            const string& cuerpo, const string& peticion) {
    const string mime = "application/json; charset=utf-8";

    if (ruta == "/api/login") {
        if (metodo != "POST")
            return HTTP::construirRespuesta(405, mime,
                "{\"ok\":false,\"error\":\"Método no permitido\"}");

        string usuario, contrasena;
        if (!extraerTextoJSON(cuerpo, "usuario", usuario) ||
            !extraerTextoJSON(cuerpo, "contrasena", contrasena) ||
            usuario.empty() || contrasena.empty() ||
            usuario.size() > 128 || contrasena.size() > 256) {
            return HTTP::construirRespuesta(400, mime,
                "{\"ok\":false,\"error\":\"Datos incompletos o inválidos\"}");
        }

        auto encontrado = baseDatos.buscarUsuario(usuario);
        // En esta actividad académica se comparan contraseñas en texto plano.
        // En una aplicación real deben almacenarse hashes bcrypt o Argon2.
        if (!encontrado || encontrado->getContrasena() != contrasena) {
            cout << "[LOGIN FALLIDO] " << escaparJSON(usuario) << endl;
            return HTTP::construirRespuesta(401, mime,
                "{\"ok\":false,\"error\":\"Credenciales inválidas\"}");
        }

        string idSesion;
        try {
            idSesion = gestorSesiones.crear(encontrado->getUsuario(), encontrado->getRol());
        } catch (const exception& e) {
            cerr << "[SESSION] No se pudo crear la sesión: " << e.what() << endl;
            return HTTP::construirRespuesta(500, mime,
                "{\"ok\":false,\"error\":\"Error del servidor\"}");
        }

        cout << "[LOGIN OK] " << escaparJSON(encontrado->getUsuario())
             << " (" << escaparJSON(encontrado->getRol()) << ") sesión="
             << idSesion.substr(0, 8) << "..." << endl;
        string json = "{\"ok\":true," +
                      jsonTexto("usuario", encontrado->getUsuario()) + "," +
                      jsonTexto("nombre", encontrado->getNombre()) + "," +
                      jsonTexto("rol", encontrado->getRol()) + "}";
        const string cookie = "sessionId=" + idSesion +
            "; Path=/; HttpOnly; SameSite=Lax; Max-Age=" +
            to_string(GestorSesiones::DURACION_SESION);
        return HTTP::construirRespuestaConCookie(200, mime, json, cookie);
    }

    Sesion sesion;
    const string idSesion = extraerCookie(peticion, "sessionId");
    if (!gestorSesiones.validar(idSesion, sesion)) {
        return HTTP::construirRespuesta(401, mime,
            "{\"ok\":false,\"error\":\"No autenticado\"}");
    }

    // Cerrar sesión requiere una sesión válida, pero no un rol específico.
    if (ruta == "/api/logout") {
        if (metodo != "POST")
            return HTTP::construirRespuesta(405, mime,
                "{\"ok\":false,\"error\":\"Método no permitido\"}");
        gestorSesiones.eliminar(idSesion);
        cout << "[LOGOUT] Sesión invalidada." << endl;
        const string cookie = "sessionId=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0";
        return HTTP::construirRespuestaConCookie(200, mime, "{\"ok\":true}", cookie);
    }

    if (!router.autorizado(ruta, metodo, sesion.rol)) {
        cout << "[403] " << escaparJSON(sesion.usuario) << " ("
             << escaparJSON(sesion.rol) << ") intentó acceder a "
             << metodo << " " << ruta << endl;
        return HTTP::construirRespuesta(403, mime,
            "{\"ok\":false,\"error\":\"Acceso denegado\"}");
    }

    if (ruta == "/api/perfil" && metodo == "GET") {
        string json = "{\"ok\":true," +
                      jsonTexto("usuario", sesion.usuario) + "," +
                      jsonTexto("rol", sesion.rol) + "}";
        return HTTP::construirRespuesta(200, mime, json);
    }

    if (ruta == "/api/archivos" && metodo == "GET") {
        const auto archivos = repositorioArchivos.listar();
        string json = "[";
        for (size_t i = 0; i < archivos.size(); ++i) {
            if (i) json += ",";
            json += "{\"id\":" + to_string(archivos[i].id) + "," +
                    jsonTexto("nombre", archivos[i].nombreOriginal) + "," +
                    "\"tamano\":" + to_string(archivos[i].tamano) + "," +
                    jsonTexto("fecha", archivos[i].fecha) + "," +
                    jsonTexto("mime", archivos[i].mime) + "," +
                    jsonTexto("usuario", archivos[i].usuario) + "}";
        }
        json += "]";
        return HTTP::construirRespuesta(200, mime, json);
    }

    if (ruta == "/api/subir" && metodo == "POST") {
        const string contentType = obtenerHeader(peticion, "Content-Type");
        if (minusculas(contentType).find("multipart/form-data") != 0)
            return HTTP::construirRespuesta(415, mime, errorJSON("Se esperaba multipart/form-data"));
        const string boundary = extraerBoundaryMultipart(contentType);
        if (boundary.empty())
            return HTTP::construirRespuesta(400, mime, errorJSON("Boundary multipart inválido"));
        string nombre, contenido;
        if (!parsearParteArchivo(cuerpo, boundary, nombre, contenido))
            return HTTP::construirRespuesta(400, mime, errorJSON("No se encontró el campo archivo"));
        nombre = sanitizarNombreArchivo(nombre);
        if (contenido.size() > MAX_ARCHIVO_BYTES)
            return HTTP::construirRespuesta(413, mime, errorJSON("Archivo demasiado grande (máximo 10 MB)"));
        if (!extensionPermitida(nombre))
            return HTTP::construirRespuesta(415, mime, errorJSON("Tipo de archivo no permitido"));
        const string tipoMime = obtenerMIME(nombre);
        InfoArchivo info;
        if (!repositorioArchivos.guardar(nombre, tipoMime, contenido, sesion.usuario, info))
            return HTTP::construirRespuesta(500, mime, errorJSON("No se pudo guardar el archivo"));
        cout << "[UPLOAD] " << escaparJSON(sesion.usuario) << " subió "
             << escaparJSON(info.nombreOriginal) << " (" << info.tamano << " bytes)" << endl;
        string json = "{\"ok\":true,\"id\":" + to_string(info.id) + "," +
                      jsonTexto("nombre", info.nombreOriginal) + "," +
                      "\"tamano\":" + to_string(info.tamano) + "," +
                      jsonTexto("fecha", info.fecha) + "," +
                      jsonTexto("mime", info.mime) + "}";
        return HTTP::construirRespuesta(201, mime, json);
    }

    if (ruta == "/api/calificaciones") {
        if (metodo == "GET") {
            // Endpoint didáctico: esta actividad prueba permisos, no persiste notas.
            if (sesion.rol == "alumno") {
                return HTTP::construirRespuesta(200, mime,
                    "{\"ok\":true," + jsonTexto("alumno", sesion.usuario) +
                    ",\"calificaciones\":[]}");
            }
            return HTTP::construirRespuesta(200, mime,
                "{\"ok\":true,\"calificaciones\":[]}");
        }
        if (metodo == "POST") {
            return HTTP::construirRespuesta(200, mime,
                "{\"ok\":true,\"mensaje\":\"Acceso autorizado para registrar calificaciones (demostración)\"}");
        }
    }

    if (ruta == "/api/eliminarUsuario" && metodo == "DELETE") {
        string usuario;
        if (!extraerTextoJSON(cuerpo, "usuario", usuario) || usuario.empty())
            return HTTP::construirRespuesta(400, mime, errorJSON("Falta el usuario"));
        if (!baseDatos.eliminarUsuario(usuario))
            return HTTP::construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        return HTTP::construirRespuesta(200, mime, "{\"ok\":true}");
    }

    if (ruta == "/api/menus" && metodo == "GET") {
        // Polimorfismo: no se pregunta el rol; se invoca el método virtual.
        auto usuarios = baseDatos.listarUsuarios();
        string json = "[";
        for (size_t i = 0; i < usuarios.size(); ++i) {
            if (i) json += ",";
            json += "{" + jsonTexto("usuario", usuarios[i]->getUsuario()) + "," +
                    jsonTexto("rol", usuarios[i]->getRol()) + "," +
                    jsonTexto("menu", usuarios[i]->obtenerMenu()) + "}";
        }
        json += "]";
        return HTTP::construirRespuesta(200, mime, json);
    }

    if (ruta == "/api/usuarios" || ruta == "/api/alumnos") {
        if (metodo == "GET") {
            auto usuarios = baseDatos.listarUsuarios();
            string json = "[";
            for (size_t i = 0; i < usuarios.size(); ++i) {
                if (i) json += ",";
                json += usuarios[i]->aJSON();
            }
            json += "]";
            return HTTP::construirRespuesta(200, mime, json);
        }
        if (metodo == "POST") {
            string nombre, usuario, contrasena, rol;
            if (!parsearCamposUsuario(cuerpo, nombre, usuario, contrasena, rol))
                return HTTP::construirRespuesta(400, mime, errorJSON("Datos inválidos"));
            auto nuevo = crearUsuario(nombre, usuario, contrasena, rol, cuerpo);
            if (!nuevo)
                return HTTP::construirRespuesta(400, mime, errorJSON("Rol inválido; use alumno, maestro o admin"));
            if (!nuevo->esValido())
                return HTTP::construirRespuesta(400, mime, errorJSON("Todos los campos comunes son obligatorios"));
            if (baseDatos.existeUsuario(usuario))
                return HTTP::construirRespuesta(409, mime, errorJSON("El usuario ya existe"));
            if (!baseDatos.guardarUsuario(*nuevo))
                return HTTP::construirRespuesta(500, mime, errorJSON("No se pudo guardar el usuario"));
            return HTTP::construirRespuesta(201, mime, nuevo->aJSON());
        }
        return HTTP::construirRespuesta(405, mime, errorJSON("Método no permitido"));
    }

    const string prefijoRol = "/api/usuarios/";
    if (ruta.rfind(prefijoRol, 0) == 0 &&
        ruta.size() > prefijoRol.size() + 4 &&
        ruta.compare(ruta.size() - 4, 4, "/rol") == 0 && metodo == "PUT") {
        const string usuario = ruta.substr(prefijoRol.size(),
                                           ruta.size() - prefijoRol.size() - 4);
        if (usuario.empty() || usuario.find('/') != string::npos)
            return HTTP::construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        string nuevoRol;
        if (!extraerTextoJSON(cuerpo, "rol", nuevoRol) ||
            (nuevoRol != "alumno" && nuevoRol != "maestro" && nuevoRol != "admin"))
            return HTTP::construirRespuesta(400, mime, errorJSON("Rol inválido"));
        if (usuario == sesion.usuario)
            return HTTP::construirRespuesta(403, mime, errorJSON("No puedes cambiar tu propio rol"));
        if (!baseDatos.buscarUsuario(usuario))
            return HTTP::construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        if (!baseDatos.actualizarRol(usuario, nuevoRol))
            return HTTP::construirRespuesta(500, mime, errorJSON("No se pudo actualizar el rol"));
        // La sesión conserva su rol hasta caducar o cerrarse; la nueva sesión
        // leerá el rol actualizado desde SQLite.
        cout << "[ROLE] " << escaparJSON(sesion.usuario) << " cambió el rol de "
             << escaparJSON(usuario) << " a " << escaparJSON(nuevoRol) << endl;
        return HTTP::construirRespuesta(200, mime,
            "{\"ok\":true," + jsonTexto("usuario", usuario) + "," +
            jsonTexto("rol", nuevoRol) + "}");
    }

    const string prefijo = "/api/usuarios/";
    const string prefijoAlumnos = "/api/alumnos/";
    string clave;
    if (ruta.rfind(prefijo, 0) == 0) clave = ruta.substr(prefijo.size());
    else if (ruta.rfind(prefijoAlumnos, 0) == 0) clave = ruta.substr(prefijoAlumnos.size());
    else return HTTP::construirRespuesta(404, mime, errorJSON("Endpoint no encontrado"));

    if (clave.empty() || clave.find('/') != string::npos)
        return HTTP::construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));

    if (metodo == "GET") {
        auto encontrado = baseDatos.buscarUsuario(clave);
        if (!encontrado)
            return HTTP::construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        return HTTP::construirRespuesta(200, mime, encontrado->aJSON());
    }
    if (metodo == "PUT") {
        string nombre, usuario, contrasena, rol;
        if (!parsearCamposUsuario(cuerpo, nombre, usuario, contrasena, rol) || usuario != clave)
            return HTTP::construirRespuesta(400, mime, errorJSON("Datos inválidos; el usuario debe coincidir con la ruta"));
        auto anterior = baseDatos.buscarUsuario(clave);
        if (!anterior)
            return HTTP::construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        if (contrasena.empty()) contrasena = anterior->getContrasena();
        if (clave == sesion.usuario && rol != sesion.rol)
            return HTTP::construirRespuesta(403, mime, errorJSON("No puedes cambiar tu propio rol"));
        auto actualizado = crearUsuario(nombre, usuario, contrasena, rol, cuerpo);
        if (!actualizado || !actualizado->esValido())
            return HTTP::construirRespuesta(400, mime, errorJSON("Usuario o rol inválido"));
        if (!baseDatos.actualizarUsuario(*actualizado))
            return HTTP::construirRespuesta(500, mime, errorJSON("No se pudo actualizar el usuario"));
        return HTTP::construirRespuesta(200, mime, actualizado->aJSON());
    }
    if (metodo == "DELETE") {
        if (clave == sesion.usuario)
            return HTTP::construirRespuesta(403, mime, errorJSON("No puedes eliminar tu propia cuenta"));
        if (!baseDatos.eliminarUsuario(clave))
            return HTTP::construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        cout << "[USER] " << escaparJSON(sesion.usuario) << " eliminó a "
             << escaparJSON(clave) << endl;
        return HTTP::construirRespuesta(200, mime, "{\"ok\":true}");
    }
    return HTTP::construirRespuesta(405, mime, errorJSON("Método no permitido"));
}


string ControladorAPI::servirDescarga(const string& ruta) const {
    const string prefijo = "/archivo/";
    if (ruta.rfind(prefijo, 0) != 0)
        return HTTP::construirRespuesta(404, "text/plain; charset=utf-8", "No encontrado");
    const string idTexto = ruta.substr(prefijo.size());
    if (idTexto.empty() || idTexto.find('/') != string::npos ||
        !all_of(idTexto.begin(), idTexto.end(), [](unsigned char c) { return isdigit(c); }))
        return HTTP::construirRespuesta(400, "text/plain; charset=utf-8", "ID inválido");
    int id = 0;
    try { id = stoi(idTexto); }
    catch (...) { return HTTP::construirRespuesta(400, "text/plain; charset=utf-8", "ID inválido"); }
    InfoArchivo info;
    string contenido;
    if (!repositorioArchivos.buscar(id, info) || !repositorioArchivos.leerContenido(id, contenido))
        return HTTP::construirRespuesta(404, "text/plain; charset=utf-8", "Archivo no encontrado");

    string fallback;
    for (unsigned char c : info.nombreOriginal) {
        if (c >= 0x20 && c <= 0x7e && c != '"' && c != '\\') fallback += static_cast<char>(c);
        else if (c == ' ' || c == '"' || c == '\\') fallback += '_';
        else if (c >= 0x80) fallback += '_';
    }
    if (fallback.empty()) fallback = "descarga";
    string respuesta = "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/octet-stream\r\n";
    respuesta += "Content-Length: " + to_string(contenido.size()) + "\r\n";
    respuesta += "Content-Disposition: attachment; filename=\"" + fallback +
                 "\"; filename*=UTF-8''" + codificarRFC5987(info.nombreOriginal) + "\r\n";
    respuesta += "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n";
    respuesta.append(contenido.data(), contenido.size());
    return respuesta;
}
