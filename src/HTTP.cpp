#include "HTTP.h"
#include "AppConfig.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;
namespace fs = std::filesystem;

namespace HTTP {

string escaparJSON(const string& texto) {
    string salida;
    for (unsigned char c : texto) {
        switch (c) {
            case '"':  salida += "\\\""; break;
            case '\\': salida += "\\\\"; break;
            case '\b': salida += "\\b"; break;
            case '\f': salida += "\\f"; break;
            case '\n': salida += "\\n"; break;
            case '\r': salida += "\\r"; break;
            case '\t': salida += "\\t"; break;
            default:
                if (c < 0x20) {
                    const char hex[] = "0123456789abcdef";
                    salida += "\\u00";
                    salida += hex[c >> 4];
                    salida += hex[c & 0x0F];
                } else {
                    salida += static_cast<char>(c);
                }
        }
    }
    return salida;
}

void agregarUTF8(string& salida, unsigned int cp) {
    if (cp <= 0x7F) {
        salida += static_cast<char>(cp);
    } else if (cp <= 0x7FF) {
        salida += static_cast<char>(0xC0 | (cp >> 6));
        salida += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp <= 0xFFFF) {
        salida += static_cast<char>(0xE0 | (cp >> 12));
        salida += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        salida += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        salida += static_cast<char>(0xF0 | (cp >> 18));
        salida += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        salida += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        salida += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

bool leerHex4(const string& texto, size_t& pos, unsigned int& valor) {
    if (pos + 4 > texto.size()) return false;
    valor = 0;
    for (int i = 0; i < 4; ++i) {
        char c = texto[pos++];
        unsigned int digito;
        if (c >= '0' && c <= '9') digito = static_cast<unsigned int>(c - '0');
        else if (c >= 'a' && c <= 'f') digito = static_cast<unsigned int>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digito = static_cast<unsigned int>(c - 'A' + 10);
        else return false;
        valor = (valor << 4) | digito;
    }
    return true;
}

bool extraerTextoJSON(const string& json, const string& clave, string& valor) {
    const string patron = "\"" + clave + "\"";
    size_t pos = json.find(patron);
    if (pos == string::npos) return false;
    pos = json.find(':', pos + patron.size());
    if (pos == string::npos) return false;
    ++pos;
    while (pos < json.size() && isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;
    valor.clear();

    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '"') return true;
        if (c != '\\') {
            if (static_cast<unsigned char>(c) < 0x20) return false;
            valor += c;
            continue;
        }
        if (pos >= json.size()) return false;
        char esc = json[pos++];
        switch (esc) {
            case '"': valor += '"'; break;
            case '\\': valor += '\\'; break;
            case '/': valor += '/'; break;
            case 'b': valor += '\b'; break;
            case 'f': valor += '\f'; break;
            case 'n': valor += '\n'; break;
            case 'r': valor += '\r'; break;
            case 't': valor += '\t'; break;
            case 'u': {
                unsigned int cp;
                if (!leerHex4(json, pos, cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (pos + 2 > json.size() || json[pos] != '\\' || json[pos + 1] != 'u') return false;
                    pos += 2;
                    unsigned int bajo;
                    if (!leerHex4(json, pos, bajo) || bajo < 0xDC00 || bajo > 0xDFFF) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (bajo - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return false;
                }
                agregarUTF8(valor, cp);
                break;
            }
            default: return false;
        }
    }
    return false;
}

string errorJSON(const string& mensaje) {
    return "{\"error\":\"" + escaparJSON(mensaje) + "\"}";
}

string jsonTexto(const string& clave, const string& valor) {
    return "\"" + clave + "\":\"" + escaparJSON(valor) + "\"";
}

bool parsearCamposUsuario(const string& json, string& nombre, string& usuario,
                          string& contrasena, string& rol) {
    return extraerTextoJSON(json, "nombre", nombre) &&
           extraerTextoJSON(json, "usuario", usuario) &&
           extraerTextoJSON(json, "contrasena", contrasena) &&
           extraerTextoJSON(json, "rol", rol);
}

string leerArchivo(const string& ruta) {
    FILE* archivo = fopen(ruta.c_str(), "rb");
    if (!archivo) return "";
    string contenido;
    char buffer[4096];
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), archivo)) > 0)
        contenido.append(buffer, bytes);
    fclose(archivo);
    return contenido;
}

string obtenerMIME(const string& ruta) {
    size_t punto = ruta.find_last_of('.');
    if (punto == string::npos) return "application/octet-stream";
    string ext = ruta.substr(punto);
    transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(tolower(c));
    });
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js") return "application/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    if (ext == ".csv") return "text/csv; charset=utf-8";
    if (ext == ".pdf") return "application/pdf";
    if (ext == ".doc") return "application/msword";
    if (ext == ".docx") return "application/vnd.openxmlformats-officedocument.wordprocessingml.document";
    if (ext == ".xls") return "application/vnd.ms-excel";
    if (ext == ".xlsx") return "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet";
    if (ext == ".ppt") return "application/vnd.ms-powerpoint";
    if (ext == ".pptx") return "application/vnd.openxmlformats-officedocument.presentationml.presentation";
    if (ext == ".zip") return "application/zip";
    return "application/octet-stream";
}

string extraerMetodo(const string& peticion) {
    size_t fin = peticion.find(' ');
    return fin == string::npos ? "" : peticion.substr(0, fin);
}

string extraerRuta(const string& peticion) {
    size_t finLinea = peticion.find("\r\n");
    if (finLinea == string::npos) return "/";
    string primeraLinea = peticion.substr(0, finLinea);
    size_t inicio = primeraLinea.find(' ');
    if (inicio == string::npos) return "/";
    size_t fin = primeraLinea.find(' ', inicio + 1);
    if (fin == string::npos) return "/";
    return primeraLinea.substr(inicio + 1, fin - inicio - 1);
}

string obtenerHeader(const string& peticion, const string& nombreBuscado) {
    size_t pos = peticion.find("\r\n");
    if (pos == string::npos) return "";
    pos += 2;
    string nombre = nombreBuscado;
    transform(nombre.begin(), nombre.end(), nombre.begin(), [](unsigned char c) {
        return static_cast<char>(tolower(c));
    });
    while (pos < peticion.size()) {
        size_t fin = peticion.find("\r\n", pos);
        if (fin == string::npos || fin == pos) break;
        string linea = peticion.substr(pos, fin - pos);
        size_t dosPuntos = linea.find(':');
        if (dosPuntos != string::npos) {
            string clave = linea.substr(0, dosPuntos);
            transform(clave.begin(), clave.end(), clave.begin(), [](unsigned char c) {
                return static_cast<char>(tolower(c));
            });
            if (clave == nombre) {
                string valor = linea.substr(dosPuntos + 1);
                size_t inicio = valor.find_first_not_of(" \t");
                if (inicio == string::npos) return "";
                size_t finValor = valor.find_last_not_of(" \t");
                return valor.substr(inicio, finValor - inicio + 1);
            }
        }
        pos = fin + 2;
    }
    return "";
}

bool esContentTypeJSON(string tipo) {
    transform(tipo.begin(), tipo.end(), tipo.begin(), [](unsigned char c) {
        return static_cast<char>(tolower(c));
    });
    size_t semicolon = tipo.find(';');
    if (semicolon != string::npos) tipo.resize(semicolon);
    size_t inicio = tipo.find_first_not_of(" \t");
    size_t fin = tipo.find_last_not_of(" \t");
    if (inicio == string::npos) return false;
    return tipo.substr(inicio, fin - inicio + 1) == "application/json";
}

string extraerCookie(const string& peticion, const string& nombreBuscado) {
    string cabecera = obtenerHeader(peticion, "Cookie");
    size_t inicio = 0;
    while (inicio < cabecera.size()) {
        size_t fin = cabecera.find(';', inicio);
        if (fin == string::npos) fin = cabecera.size();
        string par = cabecera.substr(inicio, fin - inicio);
        size_t primero = par.find_first_not_of(" \t");
        if (primero != string::npos) {
            par.erase(0, primero);
            size_t igual = par.find('=');
            if (igual != string::npos) {
                string nombre = par.substr(0, igual);
                size_t ultimo = nombre.find_last_not_of(" \t");
                if (ultimo != string::npos) nombre.resize(ultimo + 1);
                if (nombre == nombreBuscado) return par.substr(igual + 1);
            }
        }
        inicio = fin + 1;
    }
    return "";
}

string normalizarRuta(string ruta) {
    size_t q = ruta.find('?');
    if (q != string::npos) ruta.resize(q);
    size_t h = ruta.find('#');
    if (h != string::npos) ruta.resize(h);
    if (ruta.empty() || ruta == "/") ruta = "/index.html";
    return ruta;
}

bool rutaSegura(const string& ruta) {
    return ruta.find("..") == string::npos;
}

bool leerCuerpo(socket_t cliente, string& peticion, string& cuerpo) {
    const size_t maxCabeceras = 65536;
    size_t separador = peticion.find("\r\n\r\n");
    while (separador == string::npos && peticion.size() < maxCabeceras) {
        char buffer[4096];
#ifdef _WIN32
        int n = recv(cliente, buffer, sizeof(buffer), 0);
#else
        ssize_t n = recv(cliente, buffer, sizeof(buffer), 0);
#endif
        if (n <= 0) return false;
        peticion.append(buffer, static_cast<size_t>(n));
        separador = peticion.find("\r\n\r\n");
    }
    if (separador == string::npos) return false;

    string headers = peticion.substr(0, separador);
    string lower = headers;
    transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(tolower(c));
    });
    size_t p = lower.find("content-length:");
    if (p == string::npos) {
        cuerpo.clear();
        return true;
    }
    p += string("content-length:").size();
    while (p < headers.size() && isspace(static_cast<unsigned char>(headers[p]))) ++p;
    size_t eol = headers.find("\r\n", p);
    string lengthText = headers.substr(p, eol == string::npos ? string::npos : eol - p);

    size_t expected;
    try {
        size_t used = 0;
        unsigned long long n = stoull(lengthText, &used);
        if (used != lengthText.size() || n > MAX_CUERPO_HTTP_BYTES) return false;
        expected = static_cast<size_t>(n);
    } catch (...) {
        return false;
    }

    cuerpo = peticion.substr(separador + 4);
    while (cuerpo.size() < expected) {
        char buffer[4096];
#ifdef _WIN32
        int n = recv(cliente, buffer, sizeof(buffer), 0);
#else
        ssize_t n = recv(cliente, buffer, sizeof(buffer), 0);
#endif
        if (n <= 0) return false;
        cuerpo.append(buffer, static_cast<size_t>(n));
    }
    if (cuerpo.size() > expected) cuerpo.resize(expected);
    return true;
}

string minusculas(string texto) {
    transform(texto.begin(), texto.end(), texto.begin(), [](unsigned char c) {
        return static_cast<char>(tolower(c));
    });
    return texto;
}

string recortar(const string& texto) {
    const size_t inicio = texto.find_first_not_of(" \t\r\n");
    if (inicio == string::npos) return "";
    const size_t fin = texto.find_last_not_of(" \t\r\n");
    return texto.substr(inicio, fin - inicio + 1);
}

string extraerBoundaryMultipart(const string& contentType) {
    const string lower = minusculas(contentType);
    size_t pos = lower.find("boundary=");
    if (pos == string::npos) return "";
    pos += 9;
    string boundary = recortar(contentType.substr(pos));
    const size_t puntoComa = boundary.find(';');
    if (puntoComa != string::npos) boundary = recortar(boundary.substr(0, puntoComa));
    if (boundary.size() >= 2 && boundary.front() == '"' && boundary.back() == '"')
        boundary = boundary.substr(1, boundary.size() - 2);
    if (boundary.empty() || boundary.size() > 200 ||
        boundary.find_first_of("\r\n") != string::npos) return "";
    return boundary;
}

bool extraerParametroDisposition(const string& headers, const string& nombre,
                                 string& valor, bool& encontrado) {
    encontrado = false;
    const string lower = minusculas(headers);
    size_t inicio = lower.find("content-disposition:");
    if (inicio == string::npos) return false;
    size_t fin = headers.find("\r\n", inicio);
    if (fin == string::npos) fin = headers.size();
    const string linea = headers.substr(inicio, fin - inicio);
    size_t pos = linea.find(';');
    while (pos != string::npos && pos < linea.size()) {
        ++pos;
        while (pos < linea.size() && isspace(static_cast<unsigned char>(linea[pos]))) ++pos;
        size_t igual = linea.find('=', pos);
        if (igual == string::npos) break;
        string clave = minusculas(recortar(linea.substr(pos, igual - pos)));
        pos = igual + 1;
        string dato;
        if (pos < linea.size() && linea[pos] == '"') {
            ++pos;
            bool cerrado = false;
            while (pos < linea.size()) {
                char c = linea[pos++];
                if (c == '"') { cerrado = true; break; }
                if (c == '\\' && pos < linea.size()) c = linea[pos++];
                dato += c;
            }
            if (!cerrado) return false;
            const size_t siguiente = linea.find(';', pos);
            pos = siguiente;
        } else {
            size_t siguiente = linea.find(';', pos);
            dato = recortar(linea.substr(pos, siguiente == string::npos ? string::npos : siguiente - pos));
            pos = siguiente;
        }
        if (clave == minusculas(nombre)) {
            valor = dato;
            encontrado = true;
            return true;
        }
    }
    return true;
}

bool parsearParteArchivo(const string& cuerpo, const string& boundary,
                         string& nombreArchivo, string& contenido) {
    const string delimitador = "--" + boundary;
    size_t pos = 0;
    while ((pos = cuerpo.find(delimitador, pos)) != string::npos) {
        pos += delimitador.size();
        if (pos + 2 <= cuerpo.size() && cuerpo.compare(pos, 2, "--") == 0) break;
        if (pos + 2 > cuerpo.size() || cuerpo.compare(pos, 2, "\r\n") != 0) continue;
        pos += 2;
        const size_t finCabeceras = cuerpo.find("\r\n\r\n", pos);
        if (finCabeceras == string::npos) return false;
        const string cabeceras = cuerpo.substr(pos, finCabeceras - pos);
        const size_t inicioBytes = finCabeceras + 4;
        size_t finBytes = cuerpo.find("\r\n" + delimitador, inicioBytes);
        while (finBytes != string::npos) {
            const size_t despues = finBytes + 2 + delimitador.size();
            if (despues + 2 <= cuerpo.size() &&
                (cuerpo.compare(despues, 2, "--") == 0 || cuerpo.compare(despues, 2, "\r\n") == 0)) break;
            finBytes = cuerpo.find("\r\n" + delimitador, finBytes + 2);
        }
        if (finBytes == string::npos) return false;

        string campo, archivo;
        bool tieneCampo = false, tieneArchivo = false;
        if (!extraerParametroDisposition(cabeceras, "name", campo, tieneCampo) ||
            !extraerParametroDisposition(cabeceras, "filename", archivo, tieneArchivo)) return false;
        if (tieneCampo && campo == "archivo" && tieneArchivo && !archivo.empty()) {
            nombreArchivo = archivo;
            contenido.assign(cuerpo.data() + inicioBytes, finBytes - inicioBytes);
            return true;
        }
        pos = finBytes + 2;
    }
    return false;
}

string sanitizarNombreArchivo(const string& recibido) {
    string nombre = recibido;
    const size_t barra = nombre.find_last_of("/\\");
    if (barra != string::npos) nombre = nombre.substr(barra + 1);
    string salida;
    for (unsigned char c : nombre) {
        if (c < 0x20 || c == 0x7f || c == '|' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '/' || c == '\\') {
            salida += '_';
        } else {
            salida += static_cast<char>(c);
        }
    }
    while (!salida.empty() && (salida.front() == '.' || isspace(static_cast<unsigned char>(salida.front()))))
        salida.erase(salida.begin());
    while (!salida.empty() && isspace(static_cast<unsigned char>(salida.back()))) salida.pop_back();
    if (salida.empty()) salida = "documento";
    if (salida.size() > 120) {
        const size_t punto = salida.find_last_of('.');
        const string extension = punto != string::npos && salida.size() - punto <= 16 ? salida.substr(punto) : "";
        const size_t limite = 120 - extension.size();
        salida = salida.substr(0, limite) + extension;
    }
    return salida;
}

bool extensionPermitida(const string& nombre) {
    string ext = fs::path(nombre).extension().string();
    ext = minusculas(ext);
    static const set<string> permitidas = {
        ".pdf", ".png", ".jpg", ".jpeg", ".gif", ".txt", ".csv",
        ".doc", ".docx", ".xls", ".xlsx", ".ppt", ".pptx", ".zip"
    };
    return permitidas.count(ext) != 0;
}

string codificarRFC5987(const string& texto) {
    ostringstream salida;
    salida << uppercase << hex;
    for (unsigned char c : texto) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            salida << static_cast<char>(c);
        else
            salida << '%' << setw(2) << setfill('0') << static_cast<unsigned int>(c);
    }
    return salida.str();
}

bool contentLengthExcedeLimite(const string& peticion) {
    const size_t fin = peticion.find("\r\n\r\n");
    if (fin == string::npos) return false;
    string headers = minusculas(peticion.substr(0, fin));
    size_t pos = headers.find("content-length:");
    if (pos == string::npos) return false;
    pos += string("content-length:").size();
    size_t end = headers.find("\r\n", pos);
    string valor = recortar(headers.substr(pos, end == string::npos ? string::npos : end - pos));
    try { return stoull(valor) > MAX_CUERPO_HTTP_BYTES; }
    catch (...) { return false; }
}


string construirRespuesta(int codigo, const string& mime, const string& cuerpo) {
    string estado;
    switch (codigo) {
        case 200: estado = "200 OK"; break;
        case 201: estado = "201 Created"; break;
        case 400: estado = "400 Bad Request"; break;
        case 401: estado = "401 Unauthorized"; break;
        case 403: estado = "403 Forbidden"; break;
        case 404: estado = "404 Not Found"; break;
        case 405: estado = "405 Method Not Allowed"; break;
        case 409: estado = "409 Conflict"; break;
        case 413: estado = "413 Payload Too Large"; break;
        case 415: estado = "415 Unsupported Media Type"; break;
        case 500: estado = "500 Internal Server Error"; break;
        default: estado = "500 Internal Server Error"; break;
    }
    return "HTTP/1.1 " + estado + "\r\n" +
           "Content-Type: " + mime + "\r\n" +
           "Content-Length: " + to_string(cuerpo.size()) + "\r\n" +
           "Connection: close\r\n\r\n" + cuerpo;
}

string construirRespuestaConCookie(int codigo, const string& mime,
                                   const string& cuerpo, const string& setCookie) {
    string respuesta = construirRespuesta(codigo, mime, cuerpo);
    const size_t finHeaders = respuesta.find("\r\n\r\n");
    if (finHeaders != string::npos)
        respuesta.insert(finHeaders, "\r\nSet-Cookie: " + setCookie);
    return respuesta;
}
} // namespace HTTP
