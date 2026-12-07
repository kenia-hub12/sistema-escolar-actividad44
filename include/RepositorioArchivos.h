#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

/**
 * @file RepositorioArchivos.h
 * @brief Declares file metadata and private upload storage operations.
 */

/**
 * @struct InfoArchivo
 * @brief Metadata record used by the file API and index file.
 */
struct InfoArchivo {
    int id = 0;
    std::string nombreOriginal;
    std::string nombreDisco;
    std::string mime;
    std::uint64_t tamano = 0;
    std::string fecha;
    std::string usuario;
};

/**
 * @class RepositorioArchivos
 * @brief Stores upload bytes outside the public directory and indexes them.
 *
 * Metadata is persisted in a pipe-delimited `index.txt` beside the uploaded
 * files. Returned IDs are used by authenticated download routes.
 */
class RepositorioArchivos {
private:
    std::filesystem::path carpeta;
    std::filesystem::path rutaIndice;
    int siguienteId = 1;
    static std::vector<std::string> dividirLinea(const std::string& linea);
    std::vector<InfoArchivo> leerIndice() const;
public:
    /** @brief Creates the storage directory and initializes its index if needed. */
    explicit RepositorioArchivos(const std::string& rutaCarpeta);
    /** @brief Lists index entries whose stored file currently exists. */
    std::vector<InfoArchivo> listar() const;
    /**
     * @brief Writes file bytes and appends their metadata to the index.
     * @param nombreOriginal Name supplied by the client.
     * @param mime MIME type recorded for the file.
     * @param contenido Binary-safe file contents.
     * @param usuario Account that submitted the file.
     * @param salida Receives the assigned ID and stored metadata on success.
     * @return `true` if both file and index entry were saved.
     */
    bool guardar(const std::string& nombreOriginal, const std::string& mime,
                 const std::string& contenido, const std::string& usuario,
                 InfoArchivo& salida);
    /** @brief Looks up a stored file by its numeric ID. */
    bool buscar(int id, InfoArchivo& salida) const;
    /** @brief Reads file bytes without text conversion. */
    bool leerContenido(int id, std::string& contenido) const;
};
