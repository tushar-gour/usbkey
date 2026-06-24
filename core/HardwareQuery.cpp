#include "HardwareQuery.h"
#include <windows.h>
#include <winioctl.h>
#include <vector>
#include <iostream>

// Helper to trim strings
static std::string Trim(const std::string& str)
{
    size_t start = str.find_first_not_of(" \t\r\n");
    size_t end = str.find_last_not_of(" \t\r\n");
    if (start != std::string::npos && end != std::string::npos)
    {
        return str.substr(start, end - start + 1);
    }
    return "";
}

// Queries device properties including Serial Number, Vendor ID and Product ID
static bool QueryDeviceDescriptor(char driveLetter, std::string& outSerial, std::string& outDesc)
{
    std::wstring volumePath = L"\\\\.\\";
    volumePath += (wchar_t)driveLetter;
    volumePath += L":";

    HANDLE hVolume = CreateFileW(
        volumePath.c_str(),
        0, // Query access
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr
    );

    if (hVolume == INVALID_HANDLE_VALUE)
        return false;

    STORAGE_DEVICE_NUMBER sdn = {0};
    DWORD bytesReturned = 0;
    BOOL success = DeviceIoControl(
        hVolume,
        IOCTL_STORAGE_GET_DEVICE_NUMBER,
        nullptr,
        0,
        &sdn,
        sizeof(sdn),
        &bytesReturned,
        nullptr
    );

    CloseHandle(hVolume);

    if (!success)
        return false;

    std::wstring physicalPath = L"\\\\.\\PhysicalDrive" + std::to_wstring(sdn.DeviceNumber);
    HANDLE hPhysical = CreateFileW(
        physicalPath.c_str(),
        0, // Query access
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr
    );

    if (hPhysical == INVALID_HANDLE_VALUE)
        return false;

    STORAGE_PROPERTY_QUERY query = {};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;

    STORAGE_DEVICE_DESCRIPTOR header = {0};
    success = DeviceIoControl(
        hPhysical,
        IOCTL_STORAGE_QUERY_PROPERTY,
        &query,
        sizeof(query),
        &header,
        sizeof(header),
        &bytesReturned,
        nullptr
    );

    if (!success)
    {
        CloseHandle(hPhysical);
        return false;
    }

    std::vector<char> buffer(header.Size);
    PSTORAGE_DEVICE_DESCRIPTOR desc = reinterpret_cast<PSTORAGE_DEVICE_DESCRIPTOR>(buffer.data());

    success = DeviceIoControl(
        hPhysical,
        IOCTL_STORAGE_QUERY_PROPERTY,
        &query,
        sizeof(query),
        desc,
        header.Size,
        &bytesReturned,
        nullptr
    );

    CloseHandle(hPhysical);

    if (!success)
        return false;

    // 1. Extract Hardware Serial Number
    if (desc->SerialNumberOffset != 0 && desc->SerialNumberOffset < desc->Size)
    {
        outSerial = Trim((char*)desc + desc->SerialNumberOffset);
    }
    else
    {
        outSerial = "";
    }

    // 2. Extract Description (Vendor + Product)
    std::string vendor = "";
    if (desc->VendorIdOffset != 0 && desc->VendorIdOffset < desc->Size)
    {
        vendor = Trim((char*)desc + desc->VendorIdOffset);
    }

    std::string product = "";
    if (desc->ProductIdOffset != 0 && desc->ProductIdOffset < desc->Size)
    {
        product = Trim((char*)desc + desc->ProductIdOffset);
    }

    if (!vendor.empty() || !product.empty())
    {
        outDesc = vendor + " " + product;
        outDesc = Trim(outDesc);
    }
    else
    {
        outDesc = "Generic USB Removable Drive";
    }

    return true;
}

std::vector<USBDeviceInfo> HardwareQuery::GetAvailableUSBDevices()
{
    std::vector<USBDeviceInfo> devices;
    DWORD drives = GetLogicalDrives();

    for (char letter = 'A'; letter <= 'Z'; letter++)
    {
        if (drives & (1 << (letter - 'A')))
        {
            std::string root = std::string(1, letter) + ":\\";
            if (GetDriveTypeA(root.c_str()) == DRIVE_REMOVABLE)
            {
                std::string serial, desc;
                if (QueryDeviceDescriptor(letter, serial, desc))
                {
                    USBDeviceInfo info;
                    info.driveRoot = root;
                    info.volumeName = GetDriveLabel(root);
                    info.hardwareSerial = serial;
                    info.description = desc;
                    
                    devices.push_back(info);
                }
            }
        }
    }
    return devices;
}

std::string HardwareQuery::GetPhysicalSerialNumber(char driveLetter)
{
    std::string serial, desc;
    if (QueryDeviceDescriptor(driveLetter, serial, desc))
    {
        return serial;
    }
    return "";
}

std::string HardwareQuery::GetDriveLabel(const std::string& driveRoot)
{
    char volumeName[MAX_PATH + 1] = {0};
    if (GetVolumeInformationA(
            driveRoot.c_str(),
            volumeName,
            sizeof(volumeName),
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            0))
    {
        std::string label = volumeName;
        return label.empty() ? "Removable Disk" : label;
    }
    return "Removable Disk";
}
