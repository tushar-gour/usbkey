#pragma once

#include <string>
#include <vector>

struct USBDeviceInfo
{
    std::string driveRoot;      // e.g. "E:\\"
    std::string volumeName;     // e.g. "MyUSBKey"
    std::string hardwareSerial; // Hardware controller serial number
    std::string description;    // Vendor ID / Product ID or description string
};

class HardwareQuery
{
public:
    // List all removable drives currently mounted
    static std::vector<USBDeviceInfo> GetAvailableUSBDevices();

    // Query physical hardware serial number for a specific drive letter
    static std::string GetPhysicalSerialNumber(char driveLetter);

    // Retrieve the volume name for a drive root
    static std::string GetDriveLabel(const std::string& driveRoot);
};
