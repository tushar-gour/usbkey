#pragma once

#include <windows.h>
#include <dbt.h>

class IDeviceEventListener
{
public:
    virtual ~IDeviceEventListener() = default;
    virtual void OnDeviceArrival(char driveLetter) = 0;
    virtual void OnDeviceRemoval(char driveLetter) = 0;
};

class DeviceMonitor
{
public:
    DeviceMonitor(HWND hWnd, IDeviceEventListener* listener);
    ~DeviceMonitor();

    // Process WM_DEVICECHANGE window message
    void HandleDeviceChange(WPARAM wParam, LPARAM lParam);

private:
    HWND m_hWnd;
    IDeviceEventListener* m_listener;
    HDEVNOTIFY m_hDevNotify;
};
