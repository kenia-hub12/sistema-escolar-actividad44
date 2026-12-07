#include "BaseDatosSQL.h"
#include "HTTP.h"

#include <filesystem>
#include <iostream>
#include <string>
#include <utility>

using namespace std;
namespace fs = std::filesystem;

namespace {
string textoColumna(sqlite3_stmt* stmt, int columna) {
    const unsigned char* valor = sqlite3_column_text(stmt, columna);
    return valor ? string(reinterpret_cast<const char*>(valor)) : string();
}
unique_ptr<Usuario> crearUsuarioDesdeFila(sqlite3_stmt* stmt) {
    const string nombre = textoColumna(stmt, 0);
    const string usuario = textoColumna(stmt, 1);
    const string contrasena = textoColumna(stmt, 2);
    const string rol = textoColumna(stmt, 3);
    if (rol == "alumno")
        return make_unique<Alumno>(nombre, usuario, contrasena,
                                   textoColumna(stmt, 4), textoColumna(stmt, 5));
    if (rol == "maestro")
        return make_unique<Maestro>(nombre, usuario, contrasena,
                                    textoColumna(stmt, 6), textoColumna(stmt, 7));
    if (rol == "admin" || rol == "administrador")
        return make_unique<Administrador>(nombre, usuario, contrasena,
                                          textoColumna(stmt, 8));
    return nullptr;
}
}

BaseDatosSQL::BaseDatosSQL(const string& ruta) : db(nullptr), rutaArchivo(ruta), conectada(false) {}
BaseDatosSQL::~BaseDatosSQL() { desconectar(); }

bool BaseDatosSQL::preparar(const char* sql, sqlite3_stmt*& stmt) const {
    stmt = nullptr;
    if (!conectada || sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        cerr << "[DB] Error al preparar consulta: "
             << (db ? sqlite3_errmsg(db) : "base de datos desconectada") << endl;
        return false;
    }
    return true;
}

bool BaseDatosSQL::columnaExiste(sqlite3* conexion, const string& columna) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(conexion, "PRAGMA table_info(usuarios)", -1,
                           &stmt, nullptr) != SQLITE_OK) return false;
    bool existe = false;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* nombre = sqlite3_column_text(stmt, 1);
        if (nombre && columna == reinterpret_cast<const char*>(nombre)) {
            existe = true; break;
        }
    }
    sqlite3_finalize(stmt);
    return existe;
}

bool BaseDatosSQL::agregarColumnaSiFalta(const string& columna) {
    if (columnaExiste(db, columna)) return true;
    const string sql = "ALTER TABLE usuarios ADD COLUMN " + columna + " TEXT";
    char* error = nullptr;
    const int rc = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        cerr << "[DB] Error al agregar columna " << columna << ": "
             << (error ? error : sqlite3_errmsg(db)) << endl;
        sqlite3_free(error); return false;
    }
    return true;
}

void BaseDatosSQL::enlazarTexto(sqlite3_stmt* stmt, int indice, const string& valor) {
    sqlite3_bind_text(stmt, indice, valor.c_str(), -1, SQLITE_TRANSIENT);
}

bool BaseDatosSQL::conectar() {
    if (conectada) return true;
    const fs::path archivo(rutaArchivo);
    if (archivo.has_parent_path()) {
        error_code ec;
        fs::create_directories(archivo.parent_path(), ec);
        if (ec) { cerr << "[DB] No se pudo crear el directorio: " << ec.message() << endl; return false; }
    }
    const int rcApertura = sqlite3_open(rutaArchivo.c_str(), &db);
    if (rcApertura != SQLITE_OK) {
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
        "usuario TEXT PRIMARY KEY NOT NULL,nombre TEXT NOT NULL,"
        "contrasena TEXT NOT NULL,rol TEXT NOT NULL,matricula TEXT,carrera TEXT,"
        "especialidad TEXT,numero_empleado TEXT,departamento TEXT)";
    char* error = nullptr;
    int rc = sqlite3_exec(db, crearTabla, nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        cerr << "[DB] Error al crear tabla: " << (error ? error : sqlite3_errmsg(db)) << endl;
        sqlite3_free(error); desconectar(); return false;
    }
    const vector<string> columnas = {"matricula", "carrera", "especialidad", "numero_empleado", "departamento"};
    for (const auto& columna : columnas) {
        if (!agregarColumnaSiFalta(columna)) { desconectar(); return false; }
    }
    cout << "[DB] Conectado a " << rutaArchivo << " y tabla usuarios lista." << endl;
    return true;
}

void BaseDatosSQL::desconectar() {
    if (!db) return;
    const int rc = sqlite3_close(db);
    if (rc != SQLITE_OK) cerr << "[DB] No se pudo cerrar limpiamente: " << sqlite3_errmsg(db) << endl;
    else { db = nullptr; conectada = false; }
}

bool BaseDatosSQL::existeUsuario(const string& usuario) const {
    sqlite3_stmt* stmt = nullptr;
    if (!preparar("SELECT 1 FROM usuarios WHERE usuario = ? LIMIT 1", stmt)) return false;
    enlazarTexto(stmt, 1, usuario);
    const bool existe = sqlite3_step(stmt) == SQLITE_ROW;
    sqlite3_finalize(stmt); return existe;
}

bool BaseDatosSQL::guardarUsuario(const Usuario& usuario) {
    if (!conectada || !usuario.esValido()) return false;
    const char* sql = "INSERT INTO usuarios (usuario,nombre,contrasena,rol,matricula,carrera,especialidad,numero_empleado,departamento) VALUES (?,?,?,?,?,?,?,?,?)";
    sqlite3_stmt* stmt = nullptr;
    if (!preparar(sql, stmt)) return false;
    const auto campos = usuario.camposEspecificos();
    enlazarTexto(stmt, 1, usuario.getUsuario()); enlazarTexto(stmt, 2, usuario.getNombre());
    enlazarTexto(stmt, 3, usuario.getContrasena()); enlazarTexto(stmt, 4, usuario.getRol());
    for (int i = 0; i < 5; ++i) enlazarTexto(stmt, i + 5, campos[static_cast<size_t>(i)]);
    const int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) cerr << "[DB] Error al insertar: " << sqlite3_errmsg(db) << endl;
    sqlite3_finalize(stmt); return rc == SQLITE_DONE;
}

bool BaseDatosSQL::actualizarUsuario(const Usuario& usuario) {
    if (!conectada || !usuario.esValido()) return false;
    const char* sql = "UPDATE usuarios SET nombre=?,contrasena=?,rol=?,matricula=?,carrera=?,especialidad=?,numero_empleado=?,departamento=? WHERE usuario=?";
    sqlite3_stmt* stmt = nullptr;
    if (!preparar(sql, stmt)) return false;
    const auto campos = usuario.camposEspecificos();
    enlazarTexto(stmt, 1, usuario.getNombre()); enlazarTexto(stmt, 2, usuario.getContrasena());
    enlazarTexto(stmt, 3, usuario.getRol());
    for (int i = 0; i < 5; ++i) enlazarTexto(stmt, i + 4, campos[static_cast<size_t>(i)]);
    enlazarTexto(stmt, 9, usuario.getUsuario());
    const int rc = sqlite3_step(stmt); const int cambios = sqlite3_changes(db);
    if (rc != SQLITE_DONE) cerr << "[DB] Error al actualizar: " << sqlite3_errmsg(db) << endl;
    sqlite3_finalize(stmt); return rc == SQLITE_DONE && cambios > 0;
}

bool BaseDatosSQL::actualizarRol(const string& usuario, const string& rol) {
    sqlite3_stmt* stmt = nullptr;
    if (!preparar("UPDATE usuarios SET rol = ? WHERE usuario = ?", stmt)) return false;
    enlazarTexto(stmt, 1, rol); enlazarTexto(stmt, 2, usuario);
    const int rc = sqlite3_step(stmt); const int cambios = sqlite3_changes(db);
    if (rc != SQLITE_DONE) cerr << "[DB] Error al cambiar rol: " << sqlite3_errmsg(db) << endl;
    sqlite3_finalize(stmt); return rc == SQLITE_DONE && cambios > 0;
}

bool BaseDatosSQL::eliminarUsuario(const string& usuario) {
    sqlite3_stmt* stmt = nullptr;
    if (!preparar("DELETE FROM usuarios WHERE usuario = ?", stmt)) return false;
    enlazarTexto(stmt, 1, usuario);
    const int rc = sqlite3_step(stmt); const int cambios = sqlite3_changes(db);
    if (rc != SQLITE_DONE) cerr << "[DB] Error al eliminar: " << sqlite3_errmsg(db) << endl;
    sqlite3_finalize(stmt); return rc == SQLITE_DONE && cambios > 0;
}

unique_ptr<Usuario> BaseDatosSQL::buscarUsuario(const string& clave) const {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT nombre,usuario,contrasena,rol,matricula,carrera,especialidad,numero_empleado,departamento FROM usuarios WHERE usuario=?";
    if (!preparar(sql, stmt)) return nullptr;
    enlazarTexto(stmt, 1, clave);
    unique_ptr<Usuario> resultado;
    if (sqlite3_step(stmt) == SQLITE_ROW) resultado = crearUsuarioDesdeFila(stmt);
    sqlite3_finalize(stmt); return resultado;
}

vector<unique_ptr<Usuario>> BaseDatosSQL::listarUsuarios() const {
    vector<unique_ptr<Usuario>> lista;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT nombre,usuario,contrasena,rol,matricula,carrera,especialidad,numero_empleado,departamento FROM usuarios ORDER BY usuario";
    if (!preparar(sql, stmt)) return lista;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        auto usuario = crearUsuarioDesdeFila(stmt);
        if (usuario) lista.push_back(move(usuario));
    }
    if (rc != SQLITE_DONE) cerr << "[DB] Error al listar: " << sqlite3_errmsg(db) << endl;
    sqlite3_finalize(stmt); return lista;
}
