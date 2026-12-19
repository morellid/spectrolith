// Percorsi portabili fra macOS e Windows e ricerca delle dipendenze di una sessione.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ris {

// Converte una stringa UTF-8 in percorso del sistema (anche con lettere accentate su Windows).
std::filesystem::path percorsoFs(const std::string& utf8);
std::string percorsoUtf8(const std::filesystem::path& p);

// Separatori '/' e niente '/' finale. "C:\\A\\b\\" -> "C:/A/b".
std::string normalizza(const std::string& percorso);
// Ultimo componente del percorso, con qualsiasi separatore.
std::string nomeFile(const std::string& percorso);
// Percorso di `percorso` relativo a `radice` con '/', confrontando senza
// distinguere maiuscole e minuscole. Vuoto se non è dentro la radice.
std::string relativo(const std::string& percorso, const std::string& radice);
std::string unisci(const std::string& radice, const std::string& relativo);
bool ugualiSenzaMaiuscole(const std::string& a, const std::string& b);

std::string sha256(const std::uint8_t* dati, std::size_t n);
std::string sha256File(const std::string& percorso); // vuoto se il file non si legge

// Accesso al file system, sostituibile nei test.
struct FileSystem {
    std::function<bool(const std::string&)> esiste;
    std::function<std::string(const std::string&)> sha256;
    // Elenca i file (percorsi completi) sotto una cartella, fino a una profondità.
    std::function<std::vector<std::string>(const std::string&, int)> elenca;
    static FileSystem reale();
};

struct Dipendenza {
    std::string percorso; // percorso assoluto al salvataggio
    std::string relativo; // relativo alla cartella progetto al salvataggio, con '/'
    std::string nome;
    std::string sha256;
    bool vuota() const { return percorso.empty() && nome.empty(); }
};

struct Risoluzione {
    bool trovata = false;
    std::string percorso;
    std::string come; // "percorso originale", "relativo alla cartella progetto", "trovato per nome e SHA-256"
    bool shaDiverso = false; // trovato un file con lo stesso nome ma contenuto diverso
};

// Cerca la dipendenza: percorso salvato, poi relativo a ciascuna radice,
// poi per nome (senza distinguere maiuscole) dentro le radici, verificando lo SHA-256.
Risoluzione risolvi(const Dipendenza& d, const std::vector<std::string>& radici, const FileSystem& fs);

// Costruisce la dipendenza di un file presente, con il relativo alla prima radice che lo contiene.
Dipendenza descriviDipendenza(const std::string& percorso, const std::vector<std::string>& radici,
                              const FileSystem& fs);

} // namespace ris
