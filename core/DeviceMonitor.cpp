#include "DeviceMonitor.h"
#include <initguid.h>
#include <usbiodef.h>
#include <iostream>

// Ensure the volume interface GUID is defined
// {53f5630d-b6bf-11d0-94f2-00a0c91efb8b}
DEFINE_GUID(GUID_DEVINTERFACE_VOLUME_LOCAL, 0x53f5630d, 0xb6bf, 0x11d0, 0x94, 0xf2, 0x00, 0xa0, 0xc9, 0x1e, 0xfb, 0x8b);

DeviceMonitor::DeviceMonitor(HWND hWnd, IDeviceEventListener* listener)
    : m_hWnd(hWnd), m_listener(listener), m_hDevNotify(nullptr)
{
    DEV_BROADCAST_DEVICEINTERFACE_W filter = {0};
    filter.dbcc_size = sizeof(filter);
    filter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
    filter.dbcc_classguid = GUID_DEVINTERFACE_VOLUME_LOCAL;

    m_hDevNotify = RegisterDeviceNotificationW(m_hWnd, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);
    if (!m_hDevNotify)
    {
        std::cerr << "[WARNING] DeviceMonitor: RegisterDeviceNotificationW failed: " << GetLastError() << std::endl;
    }
}

DeviceMonitor::~DeviceMonitor()
{
    if (m_hDevNotify)
    {
        UnregisterDeviceNotification(m_hDevNotify);
        m_hDevNotify = nullptr;
    }
}

void DeviceMonitor::HandleDeviceChange(WPARAM wParam, LPARAM lParam)
{
    if (!m_listener || !lParam)
        return;

    PDEV_BROADCAST_HDR pHdr = reinterpret_cast<PDEV_BROADCAST_HDR>(lParam);

    if (wParam == DBT_DEVICEARRIVAL || wParam == DBT_DEVICEREMOVECOMPLETE)
    {
        // We parse DBT_DEVTYP_VOLUME as it gives us logical drive letters directly
        if (pHdr->dbch_devicetype == DBT_DEVTYP_VOLUME)
        {
            PDEV_BROADCAST_VOLUME pVol = reinterpret_cast<PDEV_BROADCAST_VOLUME>(pHdr);
            
            char driveLetter = 0;
            for (int i = 0; i < 26; ++i)
            {
                if (pVol->dbcv_unitmask & (1 << i))
                {
                    driveLetter = static_cast<char>('A' + i);
                    break;
                }
            }

            if (driveLetter != 0)
            {
                if (wParam == DBT_DEVICEARRIVAL)
                {
                    m_listener->OnDeviceArrival(driveLetter);
                }
                else if (wParam == DBT_DEVICEREMOVECOMPLETE)
                {
                    m_listener->OnDeviceRemoval(driveLetter);
                }
            }
        }
    }
}
