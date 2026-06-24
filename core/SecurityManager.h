#pragma once

#include <windows.h>
#include <string>
#include <vector>

class SecurityManager
{
public:
    static SecurityManager& GetInstance();

    // Configuration / Registry State
    bool IsEnabled() const;
    void SetEnabled(bool enabled);
    bool IsKeyEnrolled() const;
    void ClearEnrollment();

    // Enrollment & Verification
    bool EnrollKey(const std::string& driveRoot, const std::string& hardwareSerial, const std::string& recoveryCode);
    bool VerifyKey(const std::string& driveRoot, const std::string& hardwareSerial);
    bool VerifyRecoveryCode(const std::string& recoveryCode);

    // Cryptographic Helpers
    static std::string GenerateRandomSecret(size_t lengthBytes);
    static std::string ComputeHMAC256(const std::string& key, const std::string& message);
    static std::string ComputeSHA256(const std::string& input);

private:
    SecurityManager() = default;
    ~SecurityManager() = default;
    SecurityManager(const SecurityManager&) = delete;
    SecurityManager& operator=(const SecurityManager&) = delete;

    // Registry Helpers
    bool WriteRegistryBinary(const std::wstring& valueName, const std::vector<BYTE>& data) const;
    bool ReadRegistryBinary(const std::wstring& valueName, std::vector<BYTE>& outData) const;
    bool WriteRegistryDword(const std::wstring& valueName, DWORD value) const;
    bool ReadRegistryDword(const std::wstring& valueName, DWORD& outValue) const;

    // DPAPI Protection
    bool EncryptData(const std::string& plainText, std::vector<BYTE>& cipherText) const;
    bool DecryptData(const std::vector<BYTE>& cipherText, std::string& plainText) const;
};
