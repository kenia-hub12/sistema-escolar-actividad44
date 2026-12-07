#pragma once

#include "Platform.h"
#include <string>

/**
 * @file HTTP.h
 * @brief Declares request parsing, validation, and HTTP response helpers.
 */

/**
 * @namespace HTTP
 * @brief Stateless helpers shared by the server and API controller.
 *
 * The namespace includes JSON text helpers, request/header parsing, safe path
 * and filename handling, multipart upload parsing, and response builders.
 */
namespace HTTP {
using std::string;

string escaparJSON(const string& texto);
bool extraerTextoJSON(const string& json, const string& clave, string& valor);
string errorJSON(const string& mensaje);
string jsonTexto(const string& clave, const string& valor);
bool parsearCamposUsuario(const string& json, string& nombre, string& usuario,
                          string& contrasena, string& rol);
string leerArchivo(const string& ruta);
string obtenerMIME(const string& ruta);
/** @brief Extracts the request method token from an HTTP request. */
string extraerMetodo(const string& peticion);
/** @brief Extracts the path portion of the request target. */
string extraerRuta(const string& peticion);
string obtenerHeader(const string& peticion, const string& nombreBuscado);
bool esContentTypeJSON(string tipo);
string extraerCookie(const string& peticion, const string& nombreBuscado);
/** @brief Removes query/fragment data and normalizes a request path. */
string normalizarRuta(string ruta);
/** @brief Rejects paths containing parent-directory traversal markers. */
bool rutaSegura(const string& ruta);
/**
 * @brief Reads a bounded request body from a connected client socket.
 * @param cliente Accepted TCP socket.
 * @param peticion Request buffer, extended as additional bytes are received.
 * @param cuerpo Receives the bytes after the HTTP header separator.
 * @return `true` when the request body was read successfully.
 */
bool leerCuerpo(socket_t cliente, string& peticion, string& cuerpo);
string minusculas(string texto);
string recortar(const string& texto);
string extraerBoundaryMultipart(const string& contentType);
/**
 * @brief Extracts the upload part named `archivo` from a multipart body.
 * @param cuerpo Raw request body.
 * @param boundary Multipart boundary from the Content-Type header.
 * @param nombreArchivo Receives the client-provided file name.
 * @param contenido Receives binary file bytes.
 * @return `true` when the expected file part is present and well-formed.
 */
bool parsearParteArchivo(const string& cuerpo, const string& boundary,
                         string& nombreArchivo, string& contenido);
/** @brief Sanitizes a client-provided filename before it is stored. */
string sanitizarNombreArchivo(const string& recibido);
/** @brief Checks whether a file extension is in the configured allowlist. */
bool extensionPermitida(const string& nombre);
string codificarRFC5987(const string& texto);
bool contentLengthExcedeLimite(const string& peticion);
/** @brief Builds an HTTP response with status, MIME type, and body. */
string construirRespuesta(int codigo, const string& mime, const string& cuerpo);
string construirRespuestaConCookie(int codigo, const string& mime,
                                   const string& cuerpo, const string& setCookie);
} // namespace HTTP
