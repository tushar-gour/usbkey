#include "SecurityManager.h"
#include <bcrypt.h>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <iostream>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

const std::wstring REG_SUBKEY = L"Software\\USBSecurityKey";
const std::wstring VAL_ENABLED = L"Enabled";
const std::wstring VAL_HASH = L"ValidationHash";
const std::wstring VAL_RECOVERY = L"RecoveryHash";
const std::string KEY_FILENAME = "security.key";

SecurityManager& SecurityManager::GetInstance()
{
    static SecurityManager instance;
    return instance;
}

bool SecurityManager::IsEnabled() const
{
    DWORD enabled = 0;
    if (ReadRegistryDword(VAL_ENABLED, enabled))
    {
        return enabled != 0;
    }
    return false;
}

void SecurityManager::SetEnabled(bool enabled)
{
    WriteRegistryDword(VAL_ENABLED, enabled ? 1 : 0);
}

bool SecurityManager::IsKeyEnrolled() const
{
    std::vector<BYTE> temp;
    return ReadRegistryBinary(VAL_HASH, temp) && !temp.empty();
}

void SecurityManager::ClearEnrollment()
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_SUBKEY.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS)
    {
        RegDeleteValueW(hKey, VAL_HASH.c_str());
        RegDeleteValueW(hKey, VAL_RECOVERY.c_str());
        RegCloseKey(hKey);
    }
    SetEnabled(false);
}

bool SecurityManager::EnrollKey(const std::string& driveRoot, const std::string& hardwareSerial, const std::string& recoveryCode)
{
    if (driveRoot.empty() || hardwareSerial.empty() || recoveryCode.empty())
        return false;

    // 1. Generate random key secret (256-bit / 32 bytes hex = 64 characters)
    std::string keySecret = GenerateRandomSecret(32);

    // 2. Write key secret to key file on USB
    std::string keyFilePath = driveRoot;
    if (keyFilePath.back() != '\\')
    {
        keyFilePath += "\\";
    }
    keyFilePath += KEY_FILENAME;

    std::ofstream keyFile(keyFilePath);
    if (!keyFile.is_open())
    {
        std::cerr << "[ERROR] SecurityManager: Failed to write key file: " << keyFilePath << std::endl;
        return false;
    }
    keyFile << keySecret;
    keyFile.close();

    // 3. Compute verification hash: HMAC-SHA256 of KeySecret using HardwareSerial as key
    std::string verificationHash = ComputeHMAC256(hardwareSerial, keySecret);

    // 4. Encrypt verification hash using DPAPI and write to registry
    std::vector<BYTE> encryptedHash;
    if (!EncryptData(verificationHash, encryptedHash) || !WriteRegistryBinary(VAL_HASH, encryptedHash))
    {
        std::cerr << "[ERROR] SecurityManager: Failed to encrypt/store verification hash" << std::endl;
        return false;
    }

    // 5. Compute SHA-256 of recovery code, encrypt with DPAPI, and store in registry
    std::string recoveryHash = ComputeSHA256(recoveryCode);
    std::vector<BYTE> encryptedRecovery;
    if (!EncryptData(recoveryHash, encryptedRecovery) || !WriteRegistryBinary(VAL_RECOVERY, encryptedRecovery))
    {
        std::cerr << "[ERROR] SecurityManager: Failed to encrypt/store recovery code" << std::endl;
        return false;
    }

    // 6. Enable monitoring by default after enrollment
    SetEnabled(true);
    return true;
}

bool SecurityManager::VerifyKey(const std::string& driveRoot, const std::string& hardwareSerial)
{
    if (driveRoot.empty() || hardwareSerial.empty())
        return false;

    // 1. Read key file from USB
    std::string keyFilePath = driveRoot;
    if (keyFilePath.back() != '\\')
    {
        keyFilePath += "\\";
    }
    keyFilePath += KEY_FILENAME;

    std::ifstream keyFile(keyFilePath);
    if (!keyFile.is_open())
        return false;

    std::string keySecret;
    std::getline(keyFile, keySecret);
    keyFile.close();

    if (keySecret.empty())
        return false;

    // 2. Compute verification hash
    std::string computedHash = ComputeHMAC256(hardwareSerial, keySecret);

    // 3. Read and decrypt validation hash from registry
    std::vector<BYTE> encryptedHash;
    if (!ReadRegistryBinary(VAL_HASH, encryptedHash))
        return false;

    std::string registeredHash;
    if (!DecryptData(encryptedHash, registeredHash))
        return false;

    // 4. Constant-time comparison (to prevent side-channel timing analysis)
    if (computedHash.size() != registeredHash.size())
        return false;

    volatile bool match = true;
    for (size_t i = 0; i < computedHash.size(); ++i)
    {
        if (computedHash[i] != registeredHash[i])
        {
            match = false;
        }
    }

    return match;
}

bool SecurityManager::VerifyRecoveryCode(const std::string& recoveryCode)
{
    if (recoveryCode.empty())
        return false;

    // 1. Compute SHA-256 of the input recovery code
    std::string inputHash = ComputeSHA256(recoveryCode);

    // 2. Read and decrypt registered recovery hash
    std::vector<BYTE> encryptedRecovery;
    if (!ReadRegistryBinary(VAL_RECOVERY, encryptedRecovery))
        return false;

    std::string registeredRecoveryHash;
    if (!DecryptData(encryptedRecovery, registeredRecoveryHash))
        return false;

    // 3. Constant-time compare
    if (inputHash.size() != registeredRecoveryHash.size())
        return false;

    volatile bool match = true;
    for (size_t i = 0; i < inputHash.size(); ++i)
    {
        if (inputHash[i] != registeredRecoveryHash[i])
        {
            match = false;
        }
    }

    return match;
}

std::string SecurityManager::GenerateRandomSecret(size_t lengthBytes)
{
    std::vector<BYTE> buffer(lengthBytes);
    BCryptGenRandom(nullptr, buffer.data(), (ULONG)buffer.size(), BCRYPT_USE_SYSTEM_PREFERRED_RNG);

    std::ostringstream ss;
    for (BYTE b : buffer)
    {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)b;
    }
    return ss.str();
}

std::string SecurityManager::ComputeHMAC256(const std::string& key, const std::string& message)
{
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    DWORD hashObjectSize = 0;
    DWORD hashSize = 0;
    DWORD cbData = 0;

    BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&hashObjectSize, sizeof(DWORD), &cbData, 0);
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashSize, sizeof(DWORD), &cbData, 0);

    std::vector<BYTE> hashObject(hashObjectSize);
    std::vector<BYTE> hash(hashSize);

    BCryptCreateHash(hAlg, &hHash, hashObject.data(), hashObjectSize, (PUCHAR)key.data(), (ULONG)key.size(), 0);
    BCryptHashData(hHash, (PUCHAR)message.data(), (ULONG)message.size(), 0);
    BCryptFinishHash(hHash, hash.data(), hashSize, 0);

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    std::ostringstream ss;
    for (BYTE b : hash)
    {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)b;
    }
    return ss.str();
}

std::string SecurityManager::ComputeSHA256(const std::string& input)
{
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    DWORD hashObjectSize = 0;
    DWORD hashSize = 0;
    DWORD cbData = 0;

    BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&hashObjectSize, sizeof(DWORD), &cbData, 0);
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashSize, sizeof(DWORD), &cbData, 0);

    std::vector<BYTE> hashObject(hashObjectSize);
    std::vector<BYTE> hash(hashSize);

    BCryptCreateHash(hAlg, &hHash, hashObject.data(), hashObjectSize, nullptr, 0, 0);
    BCryptHashData(hHash, (PUCHAR)input.data(), (ULONG)input.size(), 0);
    BCryptFinishHash(hHash, hash.data(), hashSize, 0);

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    std::ostringstream ss;
    for (BYTE b : hash)
    {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)b;
    }
    return ss.str();
}

// Registry helper methods
bool SecurityManager::WriteRegistryBinary(const std::wstring& valueName, const std::vector<BYTE>& data) const
{
    HKEY hKey = nullptr;
    LONG res = RegCreateKeyExW(HKEY_CURRENT_USER, REG_SUBKEY.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr);
    if (res != ERROR_SUCCESS)
        return false;

    res = RegSetValueExW(hKey, valueName.c_str(), 0, REG_BINARY, data.data(), (DWORD)data.size());
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

bool SecurityManager::ReadRegistryBinary(const std::wstring& valueName, std::vector<BYTE>& outData) const
{
    HKEY hKey = nullptr;
    LONG res = RegOpenKeyExW(HKEY_CURRENT_USER, REG_SUBKEY.c_str(), 0, KEY_READ, &hKey);
    if (res != ERROR_SUCCESS)
        return false;

    DWORD size = 0;
    res = RegQueryValueExW(hKey, valueName.c_str(), nullptr, nullptr, nullptr, &size);
    if (res == ERROR_SUCCESS && size > 0)
    {
        outData.resize(size);
        res = RegQueryValueExW(hKey, valueName.c_str(), nullptr, nullptr, outData.data(), &size);
    }
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

bool SecurityManager::WriteRegistryDword(const std::wstring& valueName, DWORD value) const
{
    HKEY hKey = nullptr;
    LONG res = RegCreateKeyExW(HKEY_CURRENT_USER, REG_SUBKEY.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr);
    if (res != ERROR_SUCCESS)
        return false;

    res = RegSetValueExW(hKey, valueName.c_str(), 0, REG_DWORD, (BYTE*)&value, sizeof(value));
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

bool SecurityManager::ReadRegistryDword(const std::wstring& valueName, DWORD& outValue) const
{
    HKEY hKey = nullptr;
    LONG res = RegOpenKeyExW(HKEY_CURRENT_USER, REG_SUBKEY.c_str(), 0, KEY_READ, &hKey);
    if (res != ERROR_SUCCESS)
        return false;

    DWORD size = sizeof(DWORD);
    res = RegQueryValueExW(hKey, valueName.c_str(), nullptr, nullptr, (BYTE*)&outValue, &size);
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

// DPAPI Encryption & Decryption
bool SecurityManager::EncryptData(const std::string& plainText, std::vector<BYTE>& cipherText) const
{
    DATA_BLOB dataIn;
    dataIn.pbData = (BYTE*)plainText.data();
    dataIn.cbData = (DWORD)plainText.size();

    DATA_BLOB dataOut = {0};
    // CryptProtectData encrypts data bound to the current user credentials and the current machine
    BOOL ok = CryptProtectData(&dataIn, L"USBSecurityKeyData", nullptr, nullptr, nullptr, 0, &dataOut);
    if (ok && dataOut.pbData != nullptr)
    {
        cipherText.assign(dataOut.pbData, dataOut.pbData + dataOut.cbData);
        LocalFree(dataOut.pbData);
        return true;
    }
    return false;
}

bool SecurityManager::DecryptData(const std::vector<BYTE>& cipherText, std::string& plainText) const
{
    if (cipherText.empty())
        return false;

    DATA_BLOB dataIn;
    dataIn.pbData = (BYTE*)cipherText.data();
    dataIn.cbData = (DWORD)cipherText.size();

    DATA_BLOB dataOut = {0};
    BOOL ok = CryptUnprotectData(&dataIn, nullptr, nullptr, nullptr, nullptr, 0, &dataOut);
    if (ok && dataOut.pbData != nullptr)
    {
        plainText.assign((char*)dataOut.pbData, dataOut.cbData);
        LocalFree(dataOut.pbData);
        return true;
    }
    return false;
}
