#include "TrayIcon.h"
#include "../core/SecurityManager.h"
#include <shlobj.h>
#include <iostream>

TrayIcon::TrayIcon(HWND hWnd, UINT uCallbackMsg)
    : m_hWnd(hWnd), m_uCallbackMsg(uCallbackMsg), m_created(false)
{
    ZeroMemory(&m_nid, sizeof(m_nid));
}

TrayIcon::~TrayIcon()
{
    Destroy();
    if (m_nid.hIcon)
    {
        DestroyIcon(m_nid.hIcon);
        m_nid.hIcon = nullptr;
    }
}

HICON TrayIcon::GetStockIcon(int siid, bool smallIcon)
{
    SHSTOCKICONINFO sii = {0};
    sii.cbSize = sizeof(sii);
    UINT flags = SHGSI_ICON | (smallIcon ? SHGSI_SMALLICON : SHGSI_LARGEICON);
    
    HRESULT hr = SHGetStockIconInfo(static_cast<SHSTOCKICONID>(siid), flags, &sii);
    if (SUCCEEDED(hr))
    {
        return sii.hIcon;
    }
    return nullptr;
}

bool TrayIcon::Create()
{
    if (m_created)
        return true;

    m_nid.cbSize = sizeof(m_nid);
    m_nid.hWnd = m_hWnd;
    m_nid.uID = 1;
    m_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    m_nid.uCallbackMessage = m_uCallbackMsg;
    
    // Initial state is SIID_KEY (key icon, index 81)
    m_nid.hIcon = GetStockIcon(81, true); 
    wcscpy_s(m_nid.szTip, L"USB Key Security - Loading");

    m_created = Shell_NotifyIconW(NIM_ADD, &m_nid) != FALSE;
    if (!m_created)
    {
        std::cerr << "[ERROR] TrayIcon: Shell_NotifyIcon NIM_ADD failed: " << GetLastError() << std::endl;
    }
    return m_created;
}

void TrayIcon::Destroy()
{
    if (m_created)
    {
        Shell_NotifyIconW(NIM_DELETE, &m_nid);
        m_created = false;
    }
}

void TrayIcon::UpdateState(bool isEnrolled, bool isEnabled)
{
    if (!m_created)
        return;

    HICON oldIcon = m_nid.hIcon;

    if (!isEnrolled)
    {
        // System is unconfigured: show Key icon
        m_nid.hIcon = GetStockIcon(81, true); // SIID_KEY
        wcscpy_s(m_nid.szTip, L"USB Key Security\nStatus: Unconfigured");
    }
    else if (isEnabled)
    {
        // System is armed and active: show Shield icon
        m_nid.hIcon = GetStockIcon(77, true); // SIID_SHIELD
        wcscpy_s(m_nid.szTip, L"USB Key Security\nStatus: Protection Active");
    }
    else
    {
        // System is temporary bypassed or disabled: show Lock icon
        m_nid.hIcon = GetStockIcon(47, true); // SIID_LOCK
        wcscpy_s(m_nid.szTip, L"USB Key Security\nStatus: Bypassed / Disabled");
    }

    m_nid.uFlags = NIF_ICON | NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &m_nid);

    // Free the previous icon handle to prevent system resource leaks
    if (oldIcon && oldIcon != m_nid.hIcon)
    {
        DestroyIcon(oldIcon);
    }
}

void TrayIcon::ShowNotification(const std::wstring& title, const std::wstring& message, DWORD dwInfoFlags)
{
    if (!m_created)
        return;

    NOTIFYICONDATAW nid = m_nid;
    nid.uFlags = NIF_INFO;
    wcscpy_s(nid.szInfo, message.c_str());
    wcscpy_s(nid.szInfoTitle, title.c_str());
    nid.dwInfoFlags = dwInfoFlags;

    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayIcon::ShowContextMenu(HWND hWnd)
{
    POINT pt;
    GetCursorPos(&pt);

    HMENU hMenu = CreatePopupMenu();
    if (hMenu)
    {
        bool enrolled = SecurityManager::GetInstance().IsKeyEnrolled();
        bool enabled = SecurityManager::GetInstance().IsEnabled();

        if (!enrolled)
        {
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_ENROLL, L"&Enroll USB Key...");
        }
        else
        {
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_ENROLL, L"&Re-enroll USB Key...");
            
            if (enabled)
            {
                AppendMenuW(hMenu, MF_STRING, IDM_TRAY_TOGGLE, L"&Disable Protection");
            }
            else
            {
                AppendMenuW(hMenu, MF_STRING, IDM_TRAY_TOGGLE, L"&Enable Protection");
            }

            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_BYPASS, L"Enter &Bypass Code...");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING, IDM_TRAY_RESET, L"&Clear Key / Reset Setup");
        }

        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hMenu, MF_STRING, IDM_TRAY_EXIT, L"E&xit");

        // Set foreground window before tracking popup to ensure click outside closes it
        SetForegroundWindow(hWnd);
        TrackPopupMenu(hMenu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hWnd, nullptr);
        DestroyMenu(hMenu);
    }
}
