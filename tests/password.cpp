#include <windows.h>
#include <bcrypt.h>

bool failPasswordHash = false;

// Use the real Windows function unless a test asks it to fail
NTSTATUS WINAPI BCryptDeriveKeyPBKDF2(BCRYPT_ALG_HANDLE algorithm, PUCHAR password, ULONG passwordSize,
                                    PUCHAR salt, ULONG saltSize, ULONGLONG iterations,
                                    PUCHAR hash, ULONG hashSize, ULONG flags)
{
    static const auto real = reinterpret_cast<decltype(&BCryptDeriveKeyPBKDF2)>(GetProcAddress(
        LoadLibraryExW(L"bcrypt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "BCryptDeriveKeyPBKDF2"));
    if (failPasswordHash || !real)
        return -1;
    return real(algorithm, password, passwordSize, salt, saltSize, iterations, hash, hashSize, flags);
}
