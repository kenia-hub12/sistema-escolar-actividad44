#pragma once
#include <cstddef>
#include <string>

inline constexpr int PUERTO_PREDETERMINADO = 8080;
inline const std::string CARPETA_PUBLICA_PREDETERMINADA = "public";
inline const std::string RUTA_BD_PREDETERMINADA = "data/sistema.db";
inline constexpr std::size_t MAX_ARCHIVO_BYTES = 10u * 1024u * 1024u;
inline constexpr std::size_t MAX_CUERPO_HTTP_BYTES = MAX_ARCHIVO_BYTES + 64u * 1024u;

