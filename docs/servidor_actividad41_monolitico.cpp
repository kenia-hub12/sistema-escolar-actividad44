#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <bcrypt.h>
  #pragma comment(lib, "ws2_32.lib")
  #pragma comment(lib, "bcrypt.lib")
  using socket_t = SOCKET;
  #define CLOSE_SOCKET closesocket
  #define INVALID_SOCKET_VALUE INVALID_SOCKET
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  using socket_t = int;
  #define CLOSE_SOCKET close
  #define INVALID_SOCKET_VALUE (-1)
#endif

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <ctime>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;
namespace fs = std::filesystem;

const int PUERTO_PREDETERMINADO = 8080;
const string CARPETA_PUBLICA_PREDETERMINADA = "public";
const string RUTA_BD_PREDETERMINADA = "data/sistema.db";
constexpr size_t MAX_ARCHIVO_BYTES = 10u * 1024u * 1024u;
constexpr size_t MAX_CUERPO_HTTP_BYTES = MAX_ARCHIVO_BYTES + 64u * 1024u;

namespace {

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

string textoColumna(sqlite3_stmt* stmt, int columna) {
    const unsigned char* valor = sqlite3_column_text(stmt, columna);
    return valor ? string(reinterpret_cast<const char*>(valor)) : string();
}

} // namespace

// Base abstracta: todos los tipos concretos comparten estos datos y contrato.
class Usuario {
private:
    string nombre;
    string usuario;
    string contrasena;
    string rol;

protected:
    Usuario(const string& nombre, const string& usuario,
            const string& contrasena, const string& rol)
        : nombre(nombre), usuario(usuario), contrasena(contrasena), rol(rol) {}

public:
    virtual ~Usuario() = default;

    const string& getNombre() const { return nombre; }
    const string& getUsuario() const { return usuario; }
    const string& getContrasena() const { return contrasena; }
    const string& getRol() const { return rol; }

    bool esValido() const {
        return !nombre.empty() && !usuario.empty() &&
               !contrasena.empty() && !rol.empty();
    }

    // Las posiciones son matricula, carrera, especialidad,
    // numeroEmpleado y departamento; la derivada rellena las suyas.
    virtual vector<string> camposEspecificos() const {
        return vector<string>(5);
    }

    virtual string obtenerMenu() const = 0;

    virtual string aJSON() const {
        return "{" + jsonTexto("nombre", nombre) + "," +
               jsonTexto("usuario", usuario) + "," +
               jsonTexto("rol", rol) + "}";
    }
};

class Alumno : public Usuario {
private:
    string matricula;
    string carrera;

public:
    Alumno(const string& nombre, const string& usuario, const string& contrasena,
           const string& matricula = "", const string& carrera = "")
        : Usuario(nombre, usuario, contrasena, "alumno"),
          matricula(matricula), carrera(carrera) {}

    const string& getMatricula() const { return matricula; }
    const string& getCarrera() const { return carrera; }

    vector<string> camposEspecificos() const override {
        return {matricula, carrera, "", "", ""};
    }

    string obtenerMenu() const override {
        return "[Menú Alumno]\n"
               "1. Ver calificaciones\n"
               "2. Ver materias\n"
               "3. Ver horario";
    }

    string aJSON() const override {
        string json = Usuario::aJSON();
        json.pop_back();
        return json + "," + jsonTexto("matricula", matricula) + "," +
               jsonTexto("carrera", carrera) + "}";
    }
};

class Maestro : public Usuario {
private:
    string especialidad;
    string numeroEmpleado;

public:
    Maestro(const string& nombre, const string& usuario, const string& contrasena,
            const string& especialidad = "", const string& numeroEmpleado = "")
        : Usuario(nombre, usuario, contrasena, "maestro"),
          especialidad(especialidad), numeroEmpleado(numeroEmpleado) {}

    const string& getEspecialidad() const { return especialidad; }
    const string& getNumeroEmpleado() const { return numeroEmpleado; }

    vector<string> camposEspecificos() const override {
        return {"", "", especialidad, numeroEmpleado, ""};
    }

    string obtenerMenu() const override {
        return "[Menú Maestro]\n"
               "1. Ver mis materias\n"
               "2. Registrar calificaciones\n"
               "3. Ver lista de alumnos";
    }

    string aJSON() const override {
        string json = Usuario::aJSON();
        json.pop_back();
        return json + "," + jsonTexto("especialidad", especialidad) + "," +
               jsonTexto("numeroEmpleado", numeroEmpleado) + "}";
    }
};

class Administrador : public Usuario {
private:
    string departamento;

public:
    Administrador(const string& nombre, const string& usuario,
                  const string& contrasena, const string& departamento = "")
        : Usuario(nombre, usuario, contrasena, "admin"),
          departamento(departamento) {}

    const string& getDepartamento() const { return departamento; }

    vector<string> camposEspecificos() const override {
        return {"", "", "", "", departamento};
    }

    string obtenerMenu() const override {
        return "[Menú Administrador]\n"
               "1. Gestionar usuarios\n"
               "2. Ver reportes\n"
               "3. Configuración del sistema";
    }

    string aJSON() const override {
        string json = Usuario::aJSON();
        json.pop_back();
        return json + "," + jsonTexto("departamento", departamento) + "}";
    }
};

// Convierte una fila SQLite al subtipo concreto indicado por la columna rol.
unique_ptr<Usuario> crearUsuarioDesdeFila(sqlite3_stmt* stmt) {
    string nombre = textoColumna(stmt, 0);
    string usuario = textoColumna(stmt, 1);
    string contrasena = textoColumna(stmt, 2);
    string rol = textoColumna(stmt, 3);

    if (rol == "alumno") {
        return make_unique<Alumno>(nombre, usuario, contrasena,
                                   textoColumna(stmt, 4), textoColumna(stmt, 5));
    }
    if (rol == "maestro") {
        return make_unique<Maestro>(nombre, usuario, contrasena,
                                    textoColumna(stmt, 6), textoColumna(stmt, 7));
    }
    if (rol == "admin" || rol == "administrador") {
        return make_unique<Administrador>(nombre, usuario, contrasena,
                                          textoColumna(stmt, 8));
    }
    return nullptr;
}

// La persistencia SQLite está encapsulada en esta clase.
class BaseDatosSQL {
private:
    sqlite3* db;
    string rutaArchivo;
    bool conectada;

    bool preparar(const char* sql, sqlite3_stmt*& stmt) const {
        stmt = nullptr;
        if (!conectada || sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            cerr << "[DB] Error al preparar consulta: "
                 << (db ? sqlite3_errmsg(db) : "base de datos desconectada") << endl;
            return false;
        }
        return true;
    }

    static bool columnaExiste(sqlite3* conexion, const string& columna) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(conexion, "PRAGMA table_info(usuarios)", -1,
                               &stmt, nullptr) != SQLITE_OK) return false;
        bool existe = false;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* nombre = sqlite3_column_text(stmt, 1);
            if (nombre && columna == reinterpret_cast<const char*>(nombre)) {
                existe = true;
                break;
            }
        }
        sqlite3_finalize(stmt);
        return existe;
    }

    bool agregarColumnaSiFalta(const string& columna) {
        if (columnaExiste(db, columna)) return true;
        const string sql = "ALTER TABLE usuarios ADD COLUMN " + columna + " TEXT";
        char* error = nullptr;
        int rc = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error);
        if (rc != SQLITE_OK) {
            cerr << "[DB] Error al agregar columna " << columna << ": "
                 << (error ? error : sqlite3_errmsg(db)) << endl;
            sqlite3_free(error);
            return false;
        }
        return true;
    }

    static void enlazarTexto(sqlite3_stmt* stmt, int indice, const string& valor) {
        sqlite3_bind_text(stmt, indice, valor.c_str(), -1, SQLITE_TRANSIENT);
    }

public:
    explicit BaseDatosSQL(const string& ruta)
        : db(nullptr), rutaArchivo(ruta), conectada(false) {}

    ~BaseDatosSQL() { desconectar(); }
    BaseDatosSQL(const BaseDatosSQL&) = delete;
    BaseDatosSQL& operator=(const BaseDatosSQL&) = delete;

    bool conectar() {
        if (conectada) return true;
        fs::path archivo(rutaArchivo);
        if (archivo.has_parent_path()) {
            error_code ec;
            fs::create_directories(archivo.parent_path(), ec);
            if (ec) {
                cerr << "[DB] No se pudo crear el directorio: " << ec.message() << endl;
                return false;
            }
        }

        int rc = sqlite3_open(rutaArchivo.c_str(), &db);
        if (rc != SQLITE_OK) {
            cerr << "[DB] Error al abrir " << rutaArchivo << ": "
                 << (db ? sqlite3_errmsg(db) : "error de memoria") << endl;
            if (db) sqlite3_close(db);
            db = nullptr;
            return false;
        }
        conectada = true;
        sqlite3_busy_timeout(db, 3000);

        const char* crearTabla =
            "CREATE TABLE IF NOT EXISTS usuarios ("
            "usuario TEXT PRIMARY KEY NOT NULL,"
            "nombre TEXT NOT NULL,"
            "contrasena TEXT NOT NULL,"
            "rol TEXT NOT NULL,"
            "matricula TEXT, carrera TEXT, especialidad TEXT,"
            "numero_empleado TEXT, departamento TEXT)";
        char* error = nullptr;
        rc = sqlite3_exec(db, crearTabla, nullptr, nullptr, &error);
        if (rc != SQLITE_OK) {
            cerr << "[DB] Error al crear tabla: "
                 << (error ? error : sqlite3_errmsg(db)) << endl;
            sqlite3_free(error);
            desconectar();
            return false;
        }

        // Compatibilidad con la tabla de Actividad 34, que solo tenía columnas comunes.
        const vector<string> columnas = {
            "matricula", "carrera", "especialidad", "numero_empleado", "departamento"
        };
        for (const auto& columna : columnas) {
            if (!agregarColumnaSiFalta(columna)) {
                desconectar();
                return false;
            }
        }

        cout << "[DB] Conectado a " << rutaArchivo
             << " y tabla usuarios lista." << endl;
        return true;
    }

    void desconectar() {
        if (!db) return;
        int rc = sqlite3_close(db);
        if (rc != SQLITE_OK) {
            cerr << "[DB] No se pudo cerrar limpiamente: " << sqlite3_errmsg(db) << endl;
        } else {
            db = nullptr;
            conectada = false;
        }
    }

    bool existeUsuario(const string& usuario) const {
        sqlite3_stmt* stmt = nullptr;
        if (!preparar("SELECT 1 FROM usuarios WHERE usuario = ? LIMIT 1", stmt)) return false;
        enlazarTexto(stmt, 1, usuario);
        bool existe = sqlite3_step(stmt) == SQLITE_ROW;
        sqlite3_finalize(stmt);
        return existe;
    }

    bool guardarUsuario(const Usuario& u) {
        if (!conectada || !u.esValido()) return false;
        const char* sql =
            "INSERT INTO usuarios (usuario,nombre,contrasena,rol,matricula,carrera,"
            "especialidad,numero_empleado,departamento) VALUES (?,?,?,?,?,?,?,?,?)";
        sqlite3_stmt* stmt = nullptr;
        if (!preparar(sql, stmt)) return false;
        const auto campos = u.camposEspecificos();
        enlazarTexto(stmt, 1, u.getUsuario());
        enlazarTexto(stmt, 2, u.getNombre());
        enlazarTexto(stmt, 3, u.getContrasena());
        enlazarTexto(stmt, 4, u.getRol());
        for (int i = 0; i < 5; ++i) enlazarTexto(stmt, i + 5, campos[static_cast<size_t>(i)]);
        int rc = sqlite3_step(stmt);
        if (rc != SQLITE_DONE) cerr << "[DB] Error al insertar: " << sqlite3_errmsg(db) << endl;
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE;
    }

    bool actualizarUsuario(const Usuario& u) {
        if (!conectada || !u.esValido()) return false;
        const char* sql =
            "UPDATE usuarios SET nombre=?,contrasena=?,rol=?,matricula=?,carrera=?,"
            "especialidad=?,numero_empleado=?,departamento=? WHERE usuario=?";
        sqlite3_stmt* stmt = nullptr;
        if (!preparar(sql, stmt)) return false;
        const auto campos = u.camposEspecificos();
        enlazarTexto(stmt, 1, u.getNombre());
        enlazarTexto(stmt, 2, u.getContrasena());
        enlazarTexto(stmt, 3, u.getRol());
        for (int i = 0; i < 5; ++i) enlazarTexto(stmt, i + 4, campos[static_cast<size_t>(i)]);
        enlazarTexto(stmt, 9, u.getUsuario());
        int rc = sqlite3_step(stmt);
        int cambios = sqlite3_changes(db);
        if (rc != SQLITE_DONE) cerr << "[DB] Error al actualizar: " << sqlite3_errmsg(db) << endl;
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE && cambios > 0;
    }

    bool actualizarRol(const string& usuario, const string& rol) {
        sqlite3_stmt* stmt = nullptr;
        if (!preparar("UPDATE usuarios SET rol = ? WHERE usuario = ?", stmt)) return false;
        enlazarTexto(stmt, 1, rol);
        enlazarTexto(stmt, 2, usuario);
        const int rc = sqlite3_step(stmt);
        const int cambios = sqlite3_changes(db);
        if (rc != SQLITE_DONE) cerr << "[DB] Error al cambiar rol: " << sqlite3_errmsg(db) << endl;
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE && cambios > 0;
    }

    bool eliminarUsuario(const string& usuario) {
        sqlite3_stmt* stmt = nullptr;
        if (!preparar("DELETE FROM usuarios WHERE usuario = ?", stmt)) return false;
        enlazarTexto(stmt, 1, usuario);
        int rc = sqlite3_step(stmt);
        int cambios = sqlite3_changes(db);
        if (rc != SQLITE_DONE) cerr << "[DB] Error al eliminar: " << sqlite3_errmsg(db) << endl;
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE && cambios > 0;
    }

    unique_ptr<Usuario> buscarUsuario(const string& clave) const {
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT nombre,usuario,contrasena,rol,matricula,carrera,"
                           "especialidad,numero_empleado,departamento FROM usuarios WHERE usuario=?";
        if (!preparar(sql, stmt)) return nullptr;
        enlazarTexto(stmt, 1, clave);
        unique_ptr<Usuario> resultado;
        if (sqlite3_step(stmt) == SQLITE_ROW) resultado = crearUsuarioDesdeFila(stmt);
        sqlite3_finalize(stmt);
        return resultado;
    }

    vector<unique_ptr<Usuario>> listarUsuarios() const {
        vector<unique_ptr<Usuario>> lista;
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT nombre,usuario,contrasena,rol,matricula,carrera,"
                          "especialidad,numero_empleado,departamento FROM usuarios ORDER BY usuario";
        if (!preparar(sql, stmt)) return lista;
        int rc;
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            auto usuario = crearUsuarioDesdeFila(stmt);
            if (usuario) lista.push_back(move(usuario));
        }
        if (rc != SQLITE_DONE) cerr << "[DB] Error al listar: " << sqlite3_errmsg(db) << endl;
        sqlite3_finalize(stmt);
        return lista;
    }
};

struct Sesion {
    string usuario;
    string rol;
    time_t creada;
    time_t ultimaActividad;
    time_t expira;
};

struct InfoArchivo {
    int id = 0;
    string nombreOriginal;
    string nombreDisco;
    string mime;
    uint64_t tamano = 0;
    string fecha;
    string usuario;
};

class RepositorioArchivos {
private:
    fs::path carpeta;
    fs::path rutaIndice;
    int siguienteId = 1;

    static vector<string> dividirLinea(const string& linea) {
        vector<string> campos;
        size_t inicio = 0;
        while (true) {
            const size_t separador = linea.find('|', inicio);
            campos.push_back(linea.substr(inicio, separador == string::npos ? string::npos : separador - inicio));
            if (separador == string::npos) break;
            inicio = separador + 1;
        }
        return campos;
    }

    vector<InfoArchivo> leerIndice() const {
        vector<InfoArchivo> lista;
        ifstream in(rutaIndice);
        string linea;
        while (getline(in, linea)) {
            const auto c = dividirLinea(linea);
            if (c.size() != 7) continue;
            try {
                InfoArchivo info;
                info.id = stoi(c[0]);
                info.nombreOriginal = c[1];
                info.nombreDisco = c[2];
                info.mime = c[3];
                info.tamano = stoull(c[4]);
                info.fecha = c[5];
                info.usuario = c[6];
                if (info.id <= 0 || info.nombreDisco.empty() ||
                    fs::path(info.nombreDisco).filename().string() != info.nombreDisco ||
                    info.nombreDisco.find("..") != string::npos) continue;
                lista.push_back(move(info));
            } catch (...) {
                continue;
            }
        }
        return lista;
    }

public:
    explicit RepositorioArchivos(const string& rutaCarpeta)
        : carpeta(fs::path(rutaCarpeta)), rutaIndice(carpeta / "index.txt") {
        error_code ec;
        fs::create_directories(carpeta, ec);
        if (ec) cerr << "[FILES] No se pudo crear uploads: " << ec.message() << endl;
        if (!ec && !fs::exists(rutaIndice)) {
            ofstream indice(rutaIndice);
            if (!indice) cerr << "[FILES] No se pudo crear index.txt" << endl;
        }
        int maximo = 0;
        for (const auto& info : leerIndice()) maximo = max(maximo, info.id);
        siguienteId = maximo + 1;
    }

    vector<InfoArchivo> listar() const {
        vector<InfoArchivo> lista;
        for (const auto& info : leerIndice()) {
            error_code ec;
            const fs::path ruta = carpeta / info.nombreDisco;
            if (fs::is_regular_file(ruta, ec) && !ec) lista.push_back(info);
        }
        return lista;
    }

    bool guardar(const string& nombreOriginal, const string& mime,
                 const string& contenido, const string& usuario, InfoArchivo& salida) {
        error_code ec;
        fs::create_directories(carpeta, ec);
        if (ec) return false;
        const string limpio = sanitizarNombreArchivo(nombreOriginal);
        const time_t ahora = time(nullptr);
        string disco;
        fs::path ruta;
        unsigned int intento = 0;
        do {
            disco = to_string(static_cast<long long>(ahora)) + "_" +
                    to_string(siguienteId) + (intento ? "_" + to_string(intento) : "") + "_" + limpio;
            ruta = carpeta / disco;
            ++intento;
        } while (fs::exists(ruta) && intento < 10000);
        if (fs::exists(ruta)) return false;

        ofstream archivo(ruta, ios::binary | ios::out);
        if (!archivo.is_open()) return false;
        if (!contenido.empty()) archivo.write(contenido.data(), static_cast<streamsize>(contenido.size()));
        archivo.close();
        if (!archivo) { fs::remove(ruta, ec); return false; }

        tm* local = localtime(&ahora);
        char fecha[16]{};
        if (local) strftime(fecha, sizeof(fecha), "%Y-%m-%d", local);
        auto seguroIndice = [](string valor) {
            for (char& c : valor) if (c == '|' || c == '\r' || c == '\n') c = '_';
            return valor;
        };
        salida.id = siguienteId;
        salida.nombreOriginal = limpio;
        salida.nombreDisco = disco;
        salida.mime = mime;
        salida.tamano = contenido.size();
        salida.fecha = fecha;
        salida.usuario = seguroIndice(usuario);

        ofstream indice(rutaIndice, ios::app);
        if (!indice.is_open()) { fs::remove(ruta, ec); return false; }
        indice << salida.id << '|' << salida.nombreOriginal << '|' << salida.nombreDisco
               << '|' << salida.mime << '|' << salida.tamano << '|' << salida.fecha
               << '|' << salida.usuario << '\n';
        indice.close();
        if (!indice) { fs::remove(ruta, ec); return false; }
        ++siguienteId;
        return true;
    }

    bool buscar(int id, InfoArchivo& salida) const {
        for (const auto& info : listar()) {
            if (info.id == id) { salida = info; return true; }
        }
        return false;
    }

    bool leerContenido(int id, string& contenido) const {
        InfoArchivo info;
        if (!buscar(id, info)) return false;
        const fs::path ruta = carpeta / info.nombreDisco;
        error_code ec;
        if (!fs::is_regular_file(ruta, ec) || ec) return false;
        ifstream archivo(ruta, ios::binary);
        if (!archivo.is_open()) return false;
        contenido.assign(istreambuf_iterator<char>(archivo), istreambuf_iterator<char>());
        return archivo.good() || archivo.eof();
    }
};

// Servidor posee BaseDatosSQL por valor (composición) y trabaja con Usuario
// mediante su interfaz virtual; no depende del subtipo concreto al generar menús.
class Servidor {
private:
    int puerto;
    socket_t socketServidor;
    string carpetaPublic;
    BaseDatosSQL baseDatos;
    RepositorioArchivos repositorioArchivos;
    unordered_map<string, Sesion> sesiones;
    map<pair<string, string>, set<string>> permisos;
    bool activo;
    static constexpr time_t DURACION_SESION = 3600;
    static constexpr time_t DURACION_INACTIVIDAD = 1800;

    bool crearSocket();
    void cargarPermisos();
    bool autorizado(const string& ruta, const string& metodo,
                    const string& rol) const;
    void enviar(socket_t cliente, const string& datos) const;
    string construirRespuesta(int codigo, const string& mime,
                              const string& cuerpo) const;
    string construirRespuestaConCookie(int codigo, const string& mime,
                                       const string& cuerpo,
                                       const string& setCookie) const;
    void responder(socket_t cliente, int codigo, const string& mime,
                   const string& cuerpo) const;
    string servirArchivo(const string& ruta) const;
    string servirDescarga(const string& ruta) const;
    string manejarAPI(const string& ruta, const string& metodo,
                      const string& cuerpo, const string& peticion);
    string generarSessionId() const;
    string crearSesion(const string& usuario, const string& rol);
    bool validarSesion(const string& id, Sesion& salida);
    void atenderCliente(socket_t cliente);
    unique_ptr<Usuario> crearUsuario(const string& nombre, const string& usuario,
                                    const string& contrasena, const string& rol,
                                    const string& json) const;

public:
    Servidor(int puerto, const string& carpetaPublic, const string& rutaBD)
        : puerto(puerto), socketServidor(INVALID_SOCKET_VALUE),
          carpetaPublic(carpetaPublic), baseDatos(rutaBD),
          repositorioArchivos("data/uploads"), activo(false) {
        cargarPermisos();
    }
    ~Servidor() { detener(); }
    Servidor(const Servidor&) = delete;
    Servidor& operator=(const Servidor&) = delete;

    void ejecutar();
    void detener();
};

void Servidor::cargarPermisos() {
    auto agregar = [this](const string& ruta, const string& metodo,
                          initializer_list<string> roles) {
        permisos[{ruta, metodo}] = set<string>(roles);
    };

    // Perfil personal: todos los usuarios autenticados.
    agregar("/api/perfil", "GET", {"admin", "maestro", "alumno"});

    // Rutas principales del ejercicio.
    agregar("/api/eliminarUsuario", "DELETE", {"admin"});
    agregar("/api/calificaciones", "GET", {"admin", "maestro", "alumno"});
    agregar("/api/calificaciones", "POST", {"admin", "maestro"});

    // Las rutas heredadas de actividades anteriores también quedan protegidas.
    // La lista completa de usuarios y sus menús solo es para administración.
    agregar("/api/menus", "GET", {"admin"});
    agregar("/api/usuarios", "GET", {"admin"});
    agregar("/api/usuarios", "POST", {"admin"});
    agregar("/api/usuarios", "PUT", {"admin"});
    agregar("/api/usuarios", "DELETE", {"admin"});

    agregar("/api/archivos", "GET", {"admin", "maestro", "alumno"});
    agregar("/api/subir", "POST", {"admin", "maestro"});

    // Maestros pueden consultar alumnos; únicamente admin puede crear.
    agregar("/api/alumnos", "GET", {"admin", "maestro"});
    agregar("/api/alumnos", "POST", {"admin"});
}

bool Servidor::autorizado(const string& ruta, const string& metodo,
                          const string& rol) const {
    const string rolCanonico = (rol == "administrador") ? "admin" : rol;
    auto regla = permisos.find({ruta, metodo});
    if (regla != permisos.end()) {
        return regla->second.count(rolCanonico) > 0;
    }

    // Recursos con identificador en la ruta: /api/usuarios/{usuario}.
    const string prefijoUsuarios = "/api/usuarios/";
    if (ruta.rfind(prefijoUsuarios, 0) == 0) {
        const string resto = ruta.substr(prefijoUsuarios.size());
        const size_t separador = resto.find('/');
        if (separador == string::npos) {
            return rolCanonico == "admin" &&
                   (metodo == "GET" || metodo == "PUT" || metodo == "DELETE");
        }
        if (resto.substr(separador) == "/rol")
            return rolCanonico == "admin" && metodo == "PUT";
    }

    // Maestros pueden consultar alumnos individuales; cambios solo admin.
    const string prefijoAlumnos = "/api/alumnos/";
    if (ruta.rfind(prefijoAlumnos, 0) == 0 &&
        ruta.find('/', prefijoAlumnos.size()) == string::npos) {
        if (metodo == "GET") return rolCanonico == "admin" || rolCanonico == "maestro";
        return rolCanonico == "admin" && (metodo == "PUT" || metodo == "DELETE");
    }

    // Denegar por defecto toda ruta/método que no tenga una regla explícita.
    return false;
}

unique_ptr<Usuario> Servidor::crearUsuario(const string& nombre,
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

string Servidor::construirRespuesta(int codigo, const string& mime,
                                    const string& cuerpo) const {
    string estado;
    switch (codigo) {
        case 200: estado = "200 OK"; break;
        case 201: estado = "201 Created"; break;
        case 400: estado = "400 Bad Request"; break;
        case 401: estado = "401 Unauthorized"; break;
        case 403: estado = "403 Forbidden"; break;
        case 404: estado = "404 Not Found"; break;
        case 405: estado = "405 Method Not Allowed"; break;
        case 415: estado = "415 Unsupported Media Type"; break;
        case 409: estado = "409 Conflict"; break;
        case 413: estado = "413 Payload Too Large"; break;
        case 500: estado = "500 Internal Server Error"; break;
        default: estado = "500 Internal Server Error"; break;
    }
    return "HTTP/1.1 " + estado + "\r\n" +
           "Content-Type: " + mime + "\r\n" +
           "Content-Length: " + to_string(cuerpo.size()) + "\r\n" +
           "Connection: close\r\n\r\n" + cuerpo;
}

string Servidor::construirRespuestaConCookie(int codigo, const string& mime,
                                              const string& cuerpo,
                                              const string& setCookie) const {
    string respuesta = construirRespuesta(codigo, mime, cuerpo);
    size_t finHeaders = respuesta.find("\r\n\r\n");
    if (finHeaders != string::npos)
        respuesta.insert(finHeaders, "\r\nSet-Cookie: " + setCookie);
    return respuesta;
}

string Servidor::generarSessionId() const {
    array<unsigned char, 16> bytes{};
#ifdef _WIN32
    NTSTATUS estado = BCryptGenRandom(nullptr, bytes.data(),
                                      static_cast<ULONG>(bytes.size()),
                                      BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (estado < 0) throw runtime_error("No se pudo obtener aleatoriedad segura");
#else
    ifstream fuente("/dev/urandom", ios::in | ios::binary);
    if (!fuente.read(reinterpret_cast<char*>(bytes.data()),
                     static_cast<streamsize>(bytes.size())))
        throw runtime_error("No se pudo obtener aleatoriedad segura");
#endif
    ostringstream id;
    id << hex << setfill('0');
    for (unsigned char byte : bytes)
        id << setw(2) << static_cast<unsigned int>(byte);
    return id.str();
}

string Servidor::crearSesion(const string& usuario, const string& rol) {
    string id;
    do {
        id = generarSessionId();
    } while (sesiones.find(id) != sesiones.end());
    const time_t ahora = time(nullptr);
    sesiones[id] = Sesion{usuario, rol, ahora, ahora, ahora + DURACION_SESION};
    return id;
}

bool Servidor::validarSesion(const string& id, Sesion& salida) {
    if (id.empty()) return false;
    auto it = sesiones.find(id);
    if (it == sesiones.end()) return false;
    const time_t ahora = time(nullptr);
    if (ahora >= it->second.expira ||
        ahora - it->second.ultimaActividad >= DURACION_INACTIVIDAD) {
        sesiones.erase(it);
        return false;
    }
    it->second.ultimaActividad = ahora;
    salida = it->second;
    return true;
}

void Servidor::responder(socket_t cliente, int codigo, const string& mime,
                         const string& cuerpo) const {
    enviar(cliente, construirRespuesta(codigo, mime, cuerpo));
}

string Servidor::servirArchivo(const string& ruta) const {
    if (!rutaSegura(ruta))
        return construirRespuesta(400, "text/plain; charset=utf-8", "Ruta no permitida");
    fs::path base = fs::path(carpetaPublic).lexically_normal();
    fs::path relativa = fs::path(ruta).relative_path().lexically_normal();
    fs::path completa = (base / relativa).lexically_normal();
    auto b = base.begin();
    auto c = completa.begin();
    for (; b != base.end() && c != completa.end() && *b == *c; ++b, ++c) {}
    if (b != base.end() || !fs::exists(completa) || !fs::is_regular_file(completa))
        return construirRespuesta(404, "text/html; charset=utf-8",
            "<h1>404 Not Found</h1><p>Recurso no encontrado</p>");
    return construirRespuesta(200, obtenerMIME(completa.string()), leerArchivo(completa.string()));
}

string Servidor::manejarAPI(const string& ruta, const string& metodo,
                            const string& cuerpo, const string& peticion) {
    const string mime = "application/json; charset=utf-8";

    if (ruta == "/api/login") {
        if (metodo != "POST")
            return construirRespuesta(405, mime,
                "{\"ok\":false,\"error\":\"Método no permitido\"}");

        string usuario, contrasena;
        if (!extraerTextoJSON(cuerpo, "usuario", usuario) ||
            !extraerTextoJSON(cuerpo, "contrasena", contrasena) ||
            usuario.empty() || contrasena.empty() ||
            usuario.size() > 128 || contrasena.size() > 256) {
            return construirRespuesta(400, mime,
                "{\"ok\":false,\"error\":\"Datos incompletos o inválidos\"}");
        }

        auto encontrado = baseDatos.buscarUsuario(usuario);
        // En esta actividad académica se comparan contraseñas en texto plano.
        // En una aplicación real deben almacenarse hashes bcrypt o Argon2.
        if (!encontrado || encontrado->getContrasena() != contrasena) {
            cout << "[LOGIN FALLIDO] " << escaparJSON(usuario) << endl;
            return construirRespuesta(401, mime,
                "{\"ok\":false,\"error\":\"Credenciales inválidas\"}");
        }

        string idSesion;
        try {
            idSesion = crearSesion(encontrado->getUsuario(), encontrado->getRol());
        } catch (const exception& e) {
            cerr << "[SESSION] No se pudo crear la sesión: " << e.what() << endl;
            return construirRespuesta(500, mime,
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
            "; Path=/; HttpOnly; SameSite=Lax; Max-Age=" + to_string(DURACION_SESION);
        return construirRespuestaConCookie(200, mime, json, cookie);
    }

    Sesion sesion;
    const string idSesion = extraerCookie(peticion, "sessionId");
    if (!validarSesion(idSesion, sesion)) {
        return construirRespuesta(401, mime,
            "{\"ok\":false,\"error\":\"No autenticado\"}");
    }

    // Cerrar sesión requiere una sesión válida, pero no un rol específico.
    if (ruta == "/api/logout") {
        if (metodo != "POST")
            return construirRespuesta(405, mime,
                "{\"ok\":false,\"error\":\"Método no permitido\"}");
        sesiones.erase(idSesion);
        cout << "[LOGOUT] Sesión invalidada." << endl;
        const string cookie = "sessionId=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0";
        return construirRespuestaConCookie(200, mime, "{\"ok\":true}", cookie);
    }

    if (!autorizado(ruta, metodo, sesion.rol)) {
        cout << "[403] " << escaparJSON(sesion.usuario) << " ("
             << escaparJSON(sesion.rol) << ") intentó acceder a "
             << metodo << " " << ruta << endl;
        return construirRespuesta(403, mime,
            "{\"ok\":false,\"error\":\"Acceso denegado\"}");
    }

    if (ruta == "/api/perfil" && metodo == "GET") {
        string json = "{\"ok\":true," +
                      jsonTexto("usuario", sesion.usuario) + "," +
                      jsonTexto("rol", sesion.rol) + "}";
        return construirRespuesta(200, mime, json);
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
        return construirRespuesta(200, mime, json);
    }

    if (ruta == "/api/subir" && metodo == "POST") {
        const string contentType = obtenerHeader(peticion, "Content-Type");
        if (minusculas(contentType).find("multipart/form-data") != 0)
            return construirRespuesta(415, mime, errorJSON("Se esperaba multipart/form-data"));
        const string boundary = extraerBoundaryMultipart(contentType);
        if (boundary.empty())
            return construirRespuesta(400, mime, errorJSON("Boundary multipart inválido"));
        string nombre, contenido;
        if (!parsearParteArchivo(cuerpo, boundary, nombre, contenido))
            return construirRespuesta(400, mime, errorJSON("No se encontró el campo archivo"));
        nombre = sanitizarNombreArchivo(nombre);
        if (contenido.size() > MAX_ARCHIVO_BYTES)
            return construirRespuesta(413, mime, errorJSON("Archivo demasiado grande (máximo 10 MB)"));
        if (!extensionPermitida(nombre))
            return construirRespuesta(415, mime, errorJSON("Tipo de archivo no permitido"));
        const string tipoMime = obtenerMIME(nombre);
        InfoArchivo info;
        if (!repositorioArchivos.guardar(nombre, tipoMime, contenido, sesion.usuario, info))
            return construirRespuesta(500, mime, errorJSON("No se pudo guardar el archivo"));
        cout << "[UPLOAD] " << escaparJSON(sesion.usuario) << " subió "
             << escaparJSON(info.nombreOriginal) << " (" << info.tamano << " bytes)" << endl;
        string json = "{\"ok\":true,\"id\":" + to_string(info.id) + "," +
                      jsonTexto("nombre", info.nombreOriginal) + "," +
                      "\"tamano\":" + to_string(info.tamano) + "," +
                      jsonTexto("fecha", info.fecha) + "," +
                      jsonTexto("mime", info.mime) + "}";
        return construirRespuesta(201, mime, json);
    }

    if (ruta == "/api/calificaciones") {
        if (metodo == "GET") {
            // Endpoint didáctico: esta actividad prueba permisos, no persiste notas.
            if (sesion.rol == "alumno") {
                return construirRespuesta(200, mime,
                    "{\"ok\":true," + jsonTexto("alumno", sesion.usuario) +
                    ",\"calificaciones\":[]}");
            }
            return construirRespuesta(200, mime,
                "{\"ok\":true,\"calificaciones\":[]}");
        }
        if (metodo == "POST") {
            return construirRespuesta(200, mime,
                "{\"ok\":true,\"mensaje\":\"Acceso autorizado para registrar calificaciones (demostración)\"}");
        }
    }

    if (ruta == "/api/eliminarUsuario" && metodo == "DELETE") {
        string usuario;
        if (!extraerTextoJSON(cuerpo, "usuario", usuario) || usuario.empty())
            return construirRespuesta(400, mime, errorJSON("Falta el usuario"));
        if (!baseDatos.eliminarUsuario(usuario))
            return construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        return construirRespuesta(200, mime, "{\"ok\":true}");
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
        return construirRespuesta(200, mime, json);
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
            return construirRespuesta(200, mime, json);
        }
        if (metodo == "POST") {
            string nombre, usuario, contrasena, rol;
            if (!parsearCamposUsuario(cuerpo, nombre, usuario, contrasena, rol))
                return construirRespuesta(400, mime, errorJSON("Datos inválidos"));
            auto nuevo = crearUsuario(nombre, usuario, contrasena, rol, cuerpo);
            if (!nuevo)
                return construirRespuesta(400, mime, errorJSON("Rol inválido; use alumno, maestro o admin"));
            if (!nuevo->esValido())
                return construirRespuesta(400, mime, errorJSON("Todos los campos comunes son obligatorios"));
            if (baseDatos.existeUsuario(usuario))
                return construirRespuesta(409, mime, errorJSON("El usuario ya existe"));
            if (!baseDatos.guardarUsuario(*nuevo))
                return construirRespuesta(500, mime, errorJSON("No se pudo guardar el usuario"));
            return construirRespuesta(201, mime, nuevo->aJSON());
        }
        return construirRespuesta(405, mime, errorJSON("Método no permitido"));
    }

    const string prefijoRol = "/api/usuarios/";
    if (ruta.rfind(prefijoRol, 0) == 0 &&
        ruta.size() > prefijoRol.size() + 4 &&
        ruta.compare(ruta.size() - 4, 4, "/rol") == 0 && metodo == "PUT") {
        const string usuario = ruta.substr(prefijoRol.size(),
                                           ruta.size() - prefijoRol.size() - 4);
        if (usuario.empty() || usuario.find('/') != string::npos)
            return construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        string nuevoRol;
        if (!extraerTextoJSON(cuerpo, "rol", nuevoRol) ||
            (nuevoRol != "alumno" && nuevoRol != "maestro" && nuevoRol != "admin"))
            return construirRespuesta(400, mime, errorJSON("Rol inválido"));
        if (usuario == sesion.usuario)
            return construirRespuesta(403, mime, errorJSON("No puedes cambiar tu propio rol"));
        if (!baseDatos.buscarUsuario(usuario))
            return construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        if (!baseDatos.actualizarRol(usuario, nuevoRol))
            return construirRespuesta(500, mime, errorJSON("No se pudo actualizar el rol"));
        // La sesión conserva su rol hasta caducar o cerrarse; la nueva sesión
        // leerá el rol actualizado desde SQLite.
        cout << "[ROLE] " << escaparJSON(sesion.usuario) << " cambió el rol de "
             << escaparJSON(usuario) << " a " << escaparJSON(nuevoRol) << endl;
        return construirRespuesta(200, mime,
            "{\"ok\":true," + jsonTexto("usuario", usuario) + "," +
            jsonTexto("rol", nuevoRol) + "}");
    }

    const string prefijo = "/api/usuarios/";
    const string prefijoAlumnos = "/api/alumnos/";
    string clave;
    if (ruta.rfind(prefijo, 0) == 0) clave = ruta.substr(prefijo.size());
    else if (ruta.rfind(prefijoAlumnos, 0) == 0) clave = ruta.substr(prefijoAlumnos.size());
    else return construirRespuesta(404, mime, errorJSON("Endpoint no encontrado"));

    if (clave.empty() || clave.find('/') != string::npos)
        return construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));

    if (metodo == "GET") {
        auto encontrado = baseDatos.buscarUsuario(clave);
        if (!encontrado)
            return construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        return construirRespuesta(200, mime, encontrado->aJSON());
    }
    if (metodo == "PUT") {
        string nombre, usuario, contrasena, rol;
        if (!parsearCamposUsuario(cuerpo, nombre, usuario, contrasena, rol) || usuario != clave)
            return construirRespuesta(400, mime, errorJSON("Datos inválidos; el usuario debe coincidir con la ruta"));
        auto anterior = baseDatos.buscarUsuario(clave);
        if (!anterior)
            return construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        if (contrasena.empty()) contrasena = anterior->getContrasena();
        if (clave == sesion.usuario && rol != sesion.rol)
            return construirRespuesta(403, mime, errorJSON("No puedes cambiar tu propio rol"));
        auto actualizado = crearUsuario(nombre, usuario, contrasena, rol, cuerpo);
        if (!actualizado || !actualizado->esValido())
            return construirRespuesta(400, mime, errorJSON("Usuario o rol inválido"));
        if (!baseDatos.actualizarUsuario(*actualizado))
            return construirRespuesta(500, mime, errorJSON("No se pudo actualizar el usuario"));
        return construirRespuesta(200, mime, actualizado->aJSON());
    }
    if (metodo == "DELETE") {
        if (clave == sesion.usuario)
            return construirRespuesta(403, mime, errorJSON("No puedes eliminar tu propia cuenta"));
        if (!baseDatos.eliminarUsuario(clave))
            return construirRespuesta(404, mime, errorJSON("Usuario no encontrado"));
        cout << "[USER] " << escaparJSON(sesion.usuario) << " eliminó a "
             << escaparJSON(clave) << endl;
        return construirRespuesta(200, mime, "{\"ok\":true}");
    }
    return construirRespuesta(405, mime, errorJSON("Método no permitido"));
}

string Servidor::servirDescarga(const string& ruta) const {
    const string prefijo = "/archivo/";
    if (ruta.rfind(prefijo, 0) != 0)
        return construirRespuesta(404, "text/plain; charset=utf-8", "No encontrado");
    const string idTexto = ruta.substr(prefijo.size());
    if (idTexto.empty() || idTexto.find('/') != string::npos ||
        !all_of(idTexto.begin(), idTexto.end(), [](unsigned char c) { return isdigit(c); }))
        return construirRespuesta(400, "text/plain; charset=utf-8", "ID inválido");
    int id = 0;
    try { id = stoi(idTexto); }
    catch (...) { return construirRespuesta(400, "text/plain; charset=utf-8", "ID inválido"); }
    InfoArchivo info;
    string contenido;
    if (!repositorioArchivos.buscar(id, info) || !repositorioArchivos.leerContenido(id, contenido))
        return construirRespuesta(404, "text/plain; charset=utf-8", "Archivo no encontrado");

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
    if (ruta == "/api/login" && metodo == "POST" &&
        !esContentTypeJSON(obtenerHeader(peticion, "Content-Type"))) {
        respuesta = construirRespuesta(415, "application/json; charset=utf-8",
            "{\"ok\":false,\"error\":\"Formato no soportado\"}");
    } else if (!rutaSegura(ruta)) {
        respuesta = construirRespuesta(400, "text/plain; charset=utf-8", "Ruta no permitida");
    } else if (ruta.rfind("/api/", 0) == 0) {
        respuesta = manejarAPI(ruta, metodo, cuerpo, peticion);
    } else if (metodo != "GET") {
        respuesta = construirRespuesta(405, "text/plain; charset=utf-8", "Metodo no permitido");
    } else if (ruta == "/admin.html") {
        Sesion sesionAdmin;
        const string idAdmin = extraerCookie(peticion, "sessionId");
        if (!validarSesion(idAdmin, sesionAdmin)) {
            respuesta = construirRespuesta(401, "text/plain; charset=utf-8",
                "No autenticado. Inicia sesión para acceder al panel.");
        } else if (sesionAdmin.rol != "admin" && sesionAdmin.rol != "administrador") {
            respuesta = construirRespuesta(403, "text/plain; charset=utf-8",
                "Acceso denegado. Solo administradores pueden abrir este panel.");
        } else {
            respuesta = servirArchivo(ruta);
        }
    } else if (ruta == "/archivos.html") {
        Sesion sesionArchivos;
        if (!validarSesion(extraerCookie(peticion, "sessionId"), sesionArchivos))
            respuesta = construirRespuesta(401, "text/plain; charset=utf-8", "No autenticado");
        else
            respuesta = servirArchivo(ruta);
    } else if (ruta.rfind("/archivo/", 0) == 0 && metodo == "GET") {
        Sesion sesionDescarga;
        if (!validarSesion(extraerCookie(peticion, "sessionId"), sesionDescarga))
            respuesta = construirRespuesta(401, "text/plain; charset=utf-8", "No autenticado");
        else
            respuesta = servirDescarga(ruta);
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

int main() {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        cerr << "Error al inicializar Winsock." << endl;
        return 1;
    }
#endif
    {
        Servidor servidor(PUERTO_PREDETERMINADO,
                          CARPETA_PUBLICA_PREDETERMINADA,
                          RUTA_BD_PREDETERMINADA);
        servidor.ejecutar();
    }
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
