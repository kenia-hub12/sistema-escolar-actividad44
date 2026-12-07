#include "Sesiones.h"
#include "Platform.h"

#include <array>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

using namespace std;

string GestorSesiones::generarSessionId() {
    array<unsigned char, 16> bytes{};
#ifdef _WIN32
    const NTSTATUS estado = BCryptGenRandom(nullptr, bytes.data(),
        static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (estado < 0) throw runtime_error("No se pudo obtener aleatoriedad segura");
#else
    ifstream fuente("/dev/urandom", ios::in | ios::binary);
    if (!fuente.read(reinterpret_cast<char*>(bytes.data()), static_cast<streamsize>(bytes.size())))
        throw runtime_error("No se pudo obtener aleatoriedad segura");
#endif
    ostringstream id; id << hex << setfill('0');
    for (unsigned char byte : bytes) id << setw(2) << static_cast<unsigned int>(byte);
    return id.str();
}

string GestorSesiones::crear(const string& usuario, const string& rol) {
    string id;
    do { id = generarSessionId(); } while (sesiones.find(id) != sesiones.end());
    const time_t ahora = time(nullptr);
    sesiones[id] = Sesion{usuario, rol, ahora, ahora, ahora + DURACION_SESION};
    return id;
}

bool GestorSesiones::validar(const string& id, Sesion& salida) {
    if (id.empty()) return false;
    auto it = sesiones.find(id);
    if (it == sesiones.end()) return false;
    const time_t ahora = time(nullptr);
    if (ahora >= it->second.expira || ahora - it->second.ultimaActividad >= DURACION_INACTIVIDAD) {
        sesiones.erase(it); return false;
    }
    it->second.ultimaActividad = ahora; salida = it->second; return true;
}

void GestorSesiones::eliminar(const string& id) { sesiones.erase(id); }
