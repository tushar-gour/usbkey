#include <windows.h>
#include <bcrypt.h>

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>
#include <iomanip>

#pragma comment(lib, "bcrypt.lib")

const std::string EXPECTED_HASH =
    "ed686cc6fc7b2299ee834997952bc811"
    "f9b7b0c614dd812778aa5101ba5b3835";

std::string Sha256(const std::string& input)
{
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;

    DWORD hashObjectSize = 0;
    DWORD hashSize = 0;
    DWORD cbData = 0;

    BCryptOpenAlgorithmProvider(
        &hAlg,
        BCRYPT_SHA256_ALGORITHM,
        nullptr,
        0
    );

    BCryptGetProperty(
        hAlg,
        BCRYPT_OBJECT_LENGTH,
        (PUCHAR)&hashObjectSize,
        sizeof(DWORD),
        &cbData,
        0
    );

    BCryptGetProperty(
        hAlg,
        BCRYPT_HASH_LENGTH,
        (PUCHAR)&hashSize,
        sizeof(DWORD),
        &cbData,
        0
    );

    std::vector<BYTE> hashObject(hashObjectSize);
    std::vector<BYTE> hash(hashSize);

    BCryptCreateHash(
        hAlg,
        &hHash,
        hashObject.data(),
        hashObjectSize,
        nullptr,
        0,
        0
    );

    BCryptHashData(
        hHash,
        (PUCHAR)input.data(),
        (ULONG)input.size(),
        0
    );

    BCryptFinishHash(
        hHash,
        hash.data(),
        hashSize,
        0
    );

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    std::ostringstream ss;

    for (BYTE b : hash)
    {
        ss << std::hex
           << std::setw(2)
           << std::setfill('0')
           << (int)b;
    }

    return ss.str();
}

std::string FindKeyDrive()
{
    DWORD drives = GetLogicalDrives();

    for (char letter = 'A'; letter <= 'Z'; letter++)
    {
        if (drives & (1 << (letter - 'A')))
        {
            std::string root =
                std::string(1, letter) + ":\\";

            if (GetDriveTypeA(root.c_str()) ==
                DRIVE_REMOVABLE)
            {
                std::ifstream file(
                    root + "tushar.key"
                );

                if (file.is_open())
                {
                    return root;
                }
            }
        }
    }

    return "";
}

bool ValidateKeyFile(const std::string& drive)
{
    std::ifstream file(
        drive + "tushar.key"
    );

    if (!file.is_open())
        return false;

    std::string secret;
    std::getline(file, secret);

    DWORD serial = 0;

    if (!GetVolumeInformationA(
            drive.c_str(),
            nullptr,
            0,
            &serial,
            nullptr,
            nullptr,
            nullptr,
            0))
    {
        return false;
    }

    std::string computed =
        Sha256(
            std::to_string(serial) +
            secret
        );

    return computed == EXPECTED_HASH;
}

bool IsAuthorizedUSBPresent()
{
    std::string drive =
        FindKeyDrive();

    if (drive.empty())
        return false;

    return ValidateKeyFile(drive);
}

int main()
{
    bool previouslyAuthorized = false;

    std::cout
        << "USB Key Service Started"
        << std::endl;

    bool authorized =
        IsAuthorizedUSBPresent();

    if (authorized)
    {
        std::cout
            << "[AUTHORIZED]"
            << std::endl;

        previouslyAuthorized = true;
    }
    else
    {
        std::cout
            << "[NO KEY DETECTED]"
            << std::endl;
    }

    while (true)
    {
        authorized =
            IsAuthorizedUSBPresent();

        if (authorized &&
            !previouslyAuthorized)
        {
            std::cout
                << "[AUTHORIZED]"
                << std::endl;

            previouslyAuthorized =
                true;
        }

        if (!authorized &&
            previouslyAuthorized)
        {
            std::cout
                << "[USB REMOVED] Locking PC..."
                << std::endl;

            LockWorkStation();

            previouslyAuthorized =
                false;
        }

        Sleep(1000);
    }

    return 0;
}