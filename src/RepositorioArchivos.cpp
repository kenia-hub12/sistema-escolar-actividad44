#include "RepositorioArchivos.h"
#include "HTTP.h"

#include <ctime>
#include <fstream>
#include <iostream>
#include <utility>

using namespace std;
namespace fs = std::filesystem;

vector<string> RepositorioArchivos::dividirLinea(const string& linea) {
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

vector<InfoArchivo> RepositorioArchivos::leerIndice() const {
    vector<InfoArchivo> lista;
    ifstream in(rutaIndice);
    string linea;
    while (getline(in, linea)) {
        const auto campos = dividirLinea(linea);
        if (campos.size() != 7) continue;
        try {
            InfoArchivo info;
            info.id = stoi(campos[0]); info.nombreOriginal = campos[1];
            info.nombreDisco = campos[2]; info.mime = campos[3];
            info.tamano = stoull(campos[4]); info.fecha = campos[5]; info.usuario = campos[6];
            if (info.id <= 0 || info.nombreDisco.empty() ||
                fs::path(info.nombreDisco).filename().string() != info.nombreDisco ||
                info.nombreDisco.find("..") != string::npos) continue;
            lista.push_back(move(info));
        } catch (...) { continue; }
    }
    return lista;
}

RepositorioArchivos::RepositorioArchivos(const string& rutaCarpeta)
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

vector<InfoArchivo> RepositorioArchivos::listar() const {
    vector<InfoArchivo> lista;
    for (const auto& info : leerIndice()) {
        error_code ec;
        if (fs::is_regular_file(carpeta / info.nombreDisco, ec) && !ec) lista.push_back(info);
    }
    return lista;
}

bool RepositorioArchivos::guardar(const string& nombreOriginal, const string& mime,
                                  const string& contenido, const string& usuario,
                                  InfoArchivo& salida) {
    error_code ec;
    fs::create_directories(carpeta, ec);
    if (ec) return false;
    const string limpio = HTTP::sanitizarNombreArchivo(nombreOriginal);
    const time_t ahora = time(nullptr);
    string disco; fs::path ruta; unsigned int intento = 0;
    do {
        disco = to_string(static_cast<long long>(ahora)) + "_" + to_string(siguienteId) +
                (intento ? "_" + to_string(intento) : "") + "_" + limpio;
        ruta = carpeta / disco; ++intento;
    } while (fs::exists(ruta) && intento < 10000);
    if (fs::exists(ruta)) return false;

    ofstream archivo(ruta, ios::binary | ios::out);
    if (!archivo.is_open()) return false;
    if (!contenido.empty()) archivo.write(contenido.data(), static_cast<streamsize>(contenido.size()));
    archivo.close();
    if (!archivo) { fs::remove(ruta, ec); return false; }

    tm* local = localtime(&ahora); char fecha[16]{};
    if (local) strftime(fecha, sizeof(fecha), "%Y-%m-%d", local);
    auto limpiarCampo = [](string valor) {
        for (char& c : valor) if (c == '|' || c == '\r' || c == '\n') c = '_';
        return valor;
    };
    salida.id = siguienteId; salida.nombreOriginal = limpio; salida.nombreDisco = disco;
    salida.mime = mime; salida.tamano = contenido.size(); salida.fecha = fecha;
    salida.usuario = limpiarCampo(usuario);

    ofstream indice(rutaIndice, ios::app);
    if (!indice.is_open()) { fs::remove(ruta, ec); return false; }
    indice << salida.id << '|' << salida.nombreOriginal << '|' << salida.nombreDisco
           << '|' << salida.mime << '|' << salida.tamano << '|' << salida.fecha
           << '|' << salida.usuario << '\n';
    indice.close();
    if (!indice) { fs::remove(ruta, ec); return false; }
    ++siguienteId; return true;
}

bool RepositorioArchivos::buscar(int id, InfoArchivo& salida) const {
    for (const auto& info : listar()) if (info.id == id) { salida = info; return true; }
    return false;
}

bool RepositorioArchivos::leerContenido(int id, string& contenido) const {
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
