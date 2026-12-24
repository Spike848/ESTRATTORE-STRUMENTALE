#pragma once

// Funzioni di Windows usate dal modulo Jobs. Niente JUCE qui: <windows.h> va in conflitto con i suoi nomi.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace es::win32
{

/** Sostituisce target con replacement in un colpo solo. Il vecchio contenuto, se c'e', diventa backup. */
bool replaceFile (const std::wstring& target, const std::wstring& replacement, const std::wstring& backup);

/** Manda un file nel Cestino. Se il disco non ne ha uno (rete, molte chiavette) il file resta dov'e' e torna false:
    non si cancella mai per sempre. */
bool moveToRecycleBin (const std::wstring& path);

/** SHA-256 in esadecimale minuscolo; vuoto se il file non si legge. */
std::string sha256 (const std::wstring& path);

/** Riga di comando con le virgolette giuste per CommandLineToArgvW / runtime C. */
std::wstring joinArguments (const std::vector<std::wstring>& arguments);
std::vector<std::wstring> splitArguments (const std::wstring& commandLine);   // usata dalla prova

struct ProcessResult
{
    bool started = false, stopped = false, silent = false;   // stopped = fermato da shouldStop, silent = nessuna uscita troppo a lungo
    int exitCode = -1;
};

/** Avvia exe direttamente, senza shell e senza finestra, e ne legge le righe (stdout + stderr) fino alla fine.
    Il processo e tutti i suoi figli vengono chiusi con shouldStop, dopo silenceLimitMs senza uscita o se l'app termina. */
ProcessResult runProcess (const std::wstring& exe, const std::vector<std::wstring>& arguments, const std::wstring& workingDir,
                          const std::function<void (const std::string&)>& onLine,
                          const std::function<bool()>& shouldStop, uint32_t silenceLimitMs);

enum class HttpResult { ok, stopped, noConnection, badStatus, tooLarge, writeError };

/** GET solo https (anche dopo i rinvii). onData restituisce false se non riesce a scrivere. */
HttpResult httpsGet (const std::wstring& url, uint64_t maxBytes,
                     const std::function<bool (const char*, size_t)>& onData,
                     const std::function<void (uint64_t done, uint64_t total)>& onProgress,   // total 0 = sconosciuto
                     const std::function<bool()>& shouldStop);

} // namespace es::win32
