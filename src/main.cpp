#include "AppConfig.h"
#include "Platform.h"
#include "Servidor.h"

#include <iostream>

int main() {
#ifdef _WIN32
    WSADATA datosWinsock;
    if (WSAStartup(MAKEWORD(2, 2), &datosWinsock) != 0) return 1;
#endif
    Servidor servidor(PUERTO_PREDETERMINADO, CARPETA_PUBLICA_PREDETERMINADA,
                      RUTA_BD_PREDETERMINADA);
    servidor.ejecutar();
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
