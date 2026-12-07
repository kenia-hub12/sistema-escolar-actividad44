#include "Servidor.h"
#include "ControladorAPI.h"
#include "AppConfig.h"
#include "HTTP.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

using namespace std;
namespace fs = std::filesystem;
using namespace HTTP;

Servidor::Servidor(int puerto, const string& carpetaPublic, const string& rutaBD)
    : puerto(puerto), socketServidor(INVALID_SOCKET_VALUE), carpetaPublic(carpetaPublic),
      baseDatos(rutaBD), repositorioArchivos("data/uploads"), activo(false) {}

Servidor::~Servidor() { detener(); }


bool Servidor::crearSocket() {
    socketServidor = socket(AF_INET, SOCK_STREAM, 0);
    if (socketServidor == INVALID_SOCKET_VALUE) {
        cerr << "[HTTP] Error al crear el socket." << endl;
        return false;
    }
    int opcion = 1;
#ifdef _WIN32
    setsockopt(socketServidor, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opcion), sizeof(opcion));
#else
    setsockopt(socketServidor, SOL_SOCKET, SO_REUSEADDR, &opcion, sizeof(opcion));
#endif
    sockaddr_in direccion{};
    direccion.sin_family = AF_INET;
    direccion.sin_addr.s_addr = INADDR_ANY;
    direccion.sin_port = htons(static_cast<unsigned short>(puerto));
    if (bind(socketServidor, reinterpret_cast<sockaddr*>(&direccion), sizeof(direccion)) != 0) {
        cerr << "[HTTP] Error en bind (¿puerto ocupado?)." << endl;
        CLOSE_SOCKET(socketServidor);
        socketServidor = INVALID_SOCKET_VALUE;
        return false;
    }
    if (listen(socketServidor, 10) != 0) {
        cerr << "[HTTP] Error en listen." << endl;
        CLOSE_SOCKET(socketServidor);
        socketServidor = INVALID_SOCKET_VALUE;
        return false;
    }
    return true;
}

void Servidor::enviar(socket_t cliente, const string& datos) const {
    size_t enviados = 0;
    while (enviados < datos.size()) {
#ifdef _WIN32
        int n = send(cliente, datos.data() + enviados,
                     static_cast<int>(datos.size() - enviados), 0);
#else
        ssize_t n = send(cliente, datos.data() + enviados,
                         datos.size() - enviados, 0);
#endif
        if (n <= 0) return;
        enviados += static_cast<size_t>(n);
    }
}

void Servidor::responder(socket_t cliente, int codigo, const string& mime,
                         const string& cuerpo) const {
    enviar(cliente, HTTP::construirRespuesta(codigo, mime, cuerpo));
}

string Servidor::servirArchivo(const string& ruta) const {
    if (!rutaSegura(ruta))
        return HTTP::construirRespuesta(400, "text/plain; charset=utf-8", "Ruta no permitida");
    fs::path base = fs::path(carpetaPublic).lexically_normal();
    fs::path relativa = fs::path(ruta).relative_path().lexically_normal();
    fs::path completa = (base / relativa).lexically_normal();
    auto b = base.begin();
    auto c = completa.begin();
    for (; b != base.end() && c != completa.end() && *b == *c; ++b, ++c) {}
    if (b != base.end() || !fs::exists(completa) || !fs::is_regular_file(completa))
        return HTTP::construirRespuesta(404, "text/html; charset=utf-8",
            "<h1>404 Not Found</h1><p>Recurso no encontrado</p>");
    return HTTP::construirRespuesta(200, obtenerMIME(completa.string()), leerArchivo(completa.string()));
}

void Servidor::atenderCliente(socket_t cliente) {
    char buffer[4096];
#ifdef _WIN32
    int bytes = recv(cliente, buffer, sizeof(buffer), 0);
#else
    ssize_t bytes = recv(cliente, buffer, sizeof(buffer), 0);
#endif
    if (bytes <= 0) {
        CLOSE_SOCKET(cliente);
        return;
    }
    string peticion(buffer, static_cast<size_t>(bytes));
    if (peticion.find("\r\n") == string::npos) {
        responder(cliente, 400, "text/plain; charset=utf-8", "Peticion invalida");
        CLOSE_SOCKET(cliente);
        return;
    }

    string metodo = extraerMetodo(peticion);
    if (metodo != "GET" && metodo != "POST" && metodo != "PUT" && metodo != "DELETE") {
        responder(cliente, 405, "text/plain; charset=utf-8", "Metodo no permitido");
        CLOSE_SOCKET(cliente);
        return;
    }

    string cuerpo;
    if (metodo == "POST" || metodo == "PUT" || metodo == "DELETE") {
        if (!leerCuerpo(cliente, peticion, cuerpo)) {
            const int codigo = contentLengthExcedeLimite(peticion) ? 413 : 400;
            responder(cliente, codigo, "application/json; charset=utf-8",
                      errorJSON(codigo == 413 ? "Solicitud demasiado grande" : "Cuerpo de la petición inválido"));
            CLOSE_SOCKET(cliente);
            return;
        }
    }

    string ruta = normalizarRuta(extraerRuta(peticion));
    string respuesta;
    ControladorAPI controlador(baseDatos, repositorioArchivos, gestorSesiones, router);
    if (ruta == "/api/login" && metodo == "POST" &&
        !esContentTypeJSON(obtenerHeader(peticion, "Content-Type"))) {
        respuesta = HTTP::construirRespuesta(415, "application/json; charset=utf-8",
            "{\"ok\":false,\"error\":\"Formato no soportado\"}");
    } else if (!rutaSegura(ruta)) {
        respuesta = HTTP::construirRespuesta(400, "text/plain; charset=utf-8", "Ruta no permitida");
    } else if (ruta.rfind("/api/", 0) == 0) {
        respuesta = controlador.manejarAPI(ruta, metodo, cuerpo, peticion);
    } else if (metodo != "GET") {
        respuesta = HTTP::construirRespuesta(405, "text/plain; charset=utf-8", "Metodo no permitido");
    } else if (ruta == "/admin.html") {
        Sesion sesionAdmin;
        const string idAdmin = extraerCookie(peticion, "sessionId");
        if (!gestorSesiones.validar(idAdmin, sesionAdmin)) {
            respuesta = HTTP::construirRespuesta(401, "text/plain; charset=utf-8",
                "No autenticado. Inicia sesión para acceder al panel.");
        } else if (sesionAdmin.rol != "admin" && sesionAdmin.rol != "administrador") {
            respuesta = HTTP::construirRespuesta(403, "text/plain; charset=utf-8",
                "Acceso denegado. Solo administradores pueden abrir este panel.");
        } else {
            respuesta = servirArchivo(ruta);
        }
    } else if (ruta == "/archivos.html") {
        Sesion sesionArchivos;
        if (!gestorSesiones.validar(extraerCookie(peticion, "sessionId"), sesionArchivos))
            respuesta = HTTP::construirRespuesta(401, "text/plain; charset=utf-8", "No autenticado");
        else
            respuesta = servirArchivo(ruta);
    } else if (ruta.rfind("/archivo/", 0) == 0 && metodo == "GET") {
        Sesion sesionDescarga;
        if (!gestorSesiones.validar(extraerCookie(peticion, "sessionId"), sesionDescarga))
            respuesta = HTTP::construirRespuesta(401, "text/plain; charset=utf-8", "No autenticado");
        else
            respuesta = controlador.servirDescarga(ruta);
    } else {
        respuesta = servirArchivo(ruta);
    }
    enviar(cliente, respuesta);
    CLOSE_SOCKET(cliente);
}

void Servidor::ejecutar() {
    if (!baseDatos.conectar()) {
        cerr << "[SERVER] No se pudo conectar a la base de datos." << endl;
        return;
    }
    if (!crearSocket()) return;
    activo = true;
    cout << "Servidor escuchando en http://localhost:" << puerto << endl;
    while (activo) {
        sockaddr_in clienteDir{};
#ifdef _WIN32
        int tam = sizeof(clienteDir);
#else
        socklen_t tam = sizeof(clienteDir);
#endif
        socket_t cliente = accept(socketServidor,
                                  reinterpret_cast<sockaddr*>(&clienteDir), &tam);
        if (cliente == INVALID_SOCKET_VALUE) {
            if (activo) cerr << "[HTTP] Error en accept." << endl;
            continue;
        }
        atenderCliente(cliente);
    }
}

void Servidor::detener() {
    activo = false;
    if (socketServidor != INVALID_SOCKET_VALUE) {
        CLOSE_SOCKET(socketServidor);
        socketServidor = INVALID_SOCKET_VALUE;
    }
    baseDatos.desconectar();
}
