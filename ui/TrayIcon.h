#pragma once

#include <windows.h>
#include <shellapi.h>
#include <string>

// Custom callback message for tray events
#define WM_TRAYICON_CALLBACK            (WM_USER + 100)

// Menu Command IDs
#define IDM_TRAY_ENROLL                 40001
#define IDM_TRAY_RESET                  40002
#define IDM_TRAY_TOGGLE                 40003
#define IDM_TRAY_BYPASS                 40004
#define IDM_TRAY_EXIT                   40005

class TrayIcon
{
public:
    TrayIcon(HWND hWnd, UINT uCallbackMsg);
    ~TrayIcon();

    bool Create();
    void Destroy();

    // Update icon appearance and tooltip based on state
    void UpdateState(bool isEnrolled, bool isEnabled);

    // Show bubble notifications
    void ShowNotification(const std::wstring& title, const std::wstring& message, DWORD dwInfoFlags = NIIF_INFO);

    // Render context menu at current cursor position
    void ShowContextMenu(HWND hWnd);

private:
    HWND m_hWnd;
    UINT m_uCallbackMsg;
    NOTIFYICONDATAW m_nid;
    bool m_created;

    // Helper to get system stock icons dynamically
    HICON GetStockIcon(int siid, bool smallIcon);
};
