#include <windows.h>
#include <iostream>
#include <vector>
#include <string>
#include "core/SecurityManager.h"
#include "core/HardwareQuery.h"
#include "core/DeviceMonitor.h"
#include "core/SessionManager.h"
#include "ui/TrayIcon.h"
#include "ui/EnrollmentWizard.h"

#define WM_TRIGGER_RECOVERY (WM_USER + 101)

// Forward declarations
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

// Global helper to check key presence on any connected drive
bool CheckActiveKeyPresence()
{
    auto devices = HardwareQuery::GetAvailableUSBDevices();
    for (const auto& dev : devices)
    {
        if (SecurityManager::GetInstance().VerifyKey(dev.driveRoot, dev.hardwareSerial))
        {
            return true;
        }
    }
    return false;
}

class AppController : public IDeviceEventListener, public ISessionEventListener
{
public:
    AppController(HWND hWnd)
        : m_hWnd(hWnd),
          m_trayIcon(hWnd, WM_TRAYICON_CALLBACK),
          m_devMonitor(hWnd, this),
          m_sessionMgr(hWnd, this),
          m_isLocked(false),
          m_recoveryActive(false)
    {
    }

    void Initialize()
    {
        m_trayIcon.Create();
        m_trayIcon.UpdateState(
            SecurityManager::GetInstance().IsKeyEnrolled(),
            SecurityManager::GetInstance().IsEnabled()
        );

        // Perform initial startup status verification
        CheckStatus();
    }

    void CheckStatus()
    {
        if (SecurityManager::GetInstance().IsKeyEnrolled() && SecurityManager::GetInstance().IsEnabled())
        {
            if (!CheckActiveKeyPresence())
            {
                // Key is missing at startup! Post message to trigger recovery sequence
                PostMessageW(m_hWnd, WM_TRIGGER_RECOVERY, 0, 0);
            }
        }
    }

    // IDeviceEventListener implementation
    void OnDeviceArrival(char driveLetter) override
    {
        if (!SecurityManager::GetInstance().IsKeyEnrolled() || !SecurityManager::GetInstance().IsEnabled())
            return;

        std::string driveRoot = std::string(1, driveLetter) + ":\\";
        std::string serial = HardwareQuery::GetPhysicalSerialNumber(driveLetter);

        // Verify if this newly inserted drive is the registered security key
        if (SecurityManager::GetInstance().VerifyKey(driveRoot, serial))
        {
            std::cout << "[INFO] Valid USB Security Key inserted on drive " << driveLetter << ":" << std::endl;
            
            // If the countdown/recovery dialog is open, auto-close it
            if (g_hActiveRecoveryDlg)
            {
                EndDialog(g_hActiveRecoveryDlg, IDOK);
            }
            
            m_trayIcon.ShowNotification(L"Access Verified", L"USB Security Key detected and authorized.", NIIF_INFO);
        }
    }

    void OnDeviceRemoval(char /*driveLetter*/) override
    {
        if (!SecurityManager::GetInstance().IsKeyEnrolled() || !SecurityManager::GetInstance().IsEnabled())
            return;

        // Re-check all remaining connected USB drives to confirm if the key is completely gone
        if (!CheckActiveKeyPresence())
        {
            std::cout << "[WARN] Security Key removed! Locking workstation." << std::endl;
            
            // Immediately lock workstation upon removal
            LockWorkStation();
        }
    }

    // ISessionEventListener implementation
    void OnSessionLock() override
    {
        m_isLocked = true;
        // If recovery dialog is active while locking, cancel it
        if (g_hActiveRecoveryDlg)
        {
            EndDialog(g_hActiveRecoveryDlg, IDCANCEL);
        }
    }

    void OnSessionUnlock() override
    {
        m_isLocked = false;
        
        // When unlocked, check if key is present. If missing, initiate grace recovery
        if (SecurityManager::GetInstance().IsKeyEnrolled() && SecurityManager::GetInstance().IsEnabled())
        {
            if (!CheckActiveKeyPresence())
            {
                PostMessageW(m_hWnd, WM_TRIGGER_RECOVERY, 0, 0);
            }
        }
    }

    void OnSystemResume() override
    {
        // Re-verify immediately on sleep/wake resume
        if (SecurityManager::GetInstance().IsKeyEnrolled() && SecurityManager::GetInstance().IsEnabled())
        {
            if (!CheckActiveKeyPresence())
            {
                PostMessageW(m_hWnd, WM_TRIGGER_RECOVERY, 0, 0);
            }
        }
    }

    // Trigger user grace countdown and recovery dialog
    void TriggerRecovery()
    {
        if (m_recoveryActive)
            return;

        m_recoveryActive = true;

        // Perform a quick double-check to avoid races
        if (CheckActiveKeyPresence())
        {
            m_recoveryActive = false;
            return;
        }

        m_trayIcon.ShowNotification(
            L"Key Missing",
            L"USB Security Key is missing. Insert key or enter bypass code in 10 seconds.",
            NIIF_WARNING
        );

        // Show modal Recovery Prompt (blocks parent but runs nested loop)
        bool success = EnrollmentWizard::ShowRecoveryDialog(m_hWnd);
        m_recoveryActive = false;

        if (!success)
        {
            // Locking triggers if timer expired or user clicked cancel
            LockWorkStation();
        }
        else
        {
            // Protection successfully bypassed (disabled)
            m_trayIcon.UpdateState(true, false);
        }
    }

    void HandleTrayCallback(LPARAM lParam)
    {
        if (lParam == WM_RBUTTONUP)
        {
            m_trayIcon.ShowContextMenu(m_hWnd);
        }
        else if (lParam == WM_LBUTTONDBLCLK)
        {
            EnrollKey();
        }
    }

    void EnrollKey()
    {
        bool success = EnrollmentWizard::ShowEnrollmentDialog(m_hWnd);
        if (success)
        {
            m_trayIcon.UpdateState(true, true);
            m_trayIcon.ShowNotification(L"Enrollment Complete", L"Your USB Security Key is active.", NIIF_INFO);
        }
    }

    void ResetKey()
    {
        if (MessageBoxW(
                m_hWnd,
                L"Are you sure you want to clear your enrolled key and disable USB protection?",
                L"Confirm Reset",
                MB_YESNO | MB_ICONWARNING) == IDYES)
        {
            SecurityManager::GetInstance().ClearEnrollment();
            m_trayIcon.UpdateState(false, false);
            m_trayIcon.ShowNotification(L"Setup Cleared", L"Security Key config reset.", NIIF_INFO);
        }
    }

    void ToggleProtection()
    {
        bool enabled = SecurityManager::GetInstance().IsEnabled();
        SecurityManager::GetInstance().SetEnabled(!enabled);
        m_trayIcon.UpdateState(SecurityManager::GetInstance().IsKeyEnrolled(), !enabled);

        std::wstring msg = !enabled ? L"Key protection is now active." : L"Key protection is disabled.";
        m_trayIcon.ShowNotification(L"Protection Toggled", msg, NIIF_INFO);

        if (!enabled)
        {
            CheckStatus();
        }
    }

    void RouteDeviceChange(WPARAM wParam, LPARAM lParam)
    {
        m_devMonitor.HandleDeviceChange(wParam, lParam);
    }

    void RouteSessionChange(WPARAM wParam, LPARAM lParam)
    {
        m_sessionMgr.HandleSessionChange(wParam, lParam);
    }

    void RoutePowerBroadcast(WPARAM wParam, LPARAM lParam)
    {
        m_sessionMgr.HandlePowerBroadcast(wParam, lParam);
    }

private:
    HWND m_hWnd;
    TrayIcon m_trayIcon;
    DeviceMonitor m_devMonitor;
    SessionManager m_sessionMgr;
    bool m_isLocked;
    bool m_recoveryActive;
};

AppController* g_pController = nullptr;

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
                     _In_opt_ HINSTANCE /*hPrevInstance*/,
                     _In_ LPWSTR    /*lpCmdLine*/,
                     _In_ int       /*nCmdShow*/)
{
    // Prevent multiple instances using a named Mutex
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Global\\USBSecurityKeyMutex");
    if (hMutex == nullptr || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (hMutex)
            CloseHandle(hMutex);
        MessageBoxW(nullptr, L"USB Security Key application is already running.", L"Already Running", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    const wchar_t CLASS_NAME[] = L"USBSecurityKeyWindowClass";
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    
    RegisterClassW(&wc);

    // Create a hidden top-level window to receive broadcast messages
    HWND hWnd = CreateWindowExW(
        0,
        CLASS_NAME,
        L"USB Security Key Service Window",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        nullptr, nullptr, hInstance, nullptr
    );

    if (hWnd == nullptr)
    {
        CloseHandle(hMutex);
        return 0;
    }

    // Run message pump (ShowWindow is omitted so window remains hidden)
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CloseHandle(hMutex);
    return (int)msg.wParam;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        g_pController = new AppController(hWnd);
        g_pController->Initialize();
        break;

    case WM_DEVICECHANGE:
        if (g_pController)
            g_pController->RouteDeviceChange(wParam, lParam);
        break;

    case WM_WTSSESSION_CHANGE:
        if (g_pController)
            g_pController->RouteSessionChange(wParam, lParam);
        break;

    case WM_POWERBROADCAST:
        if (g_pController)
            g_pController->RoutePowerBroadcast(wParam, lParam);
        break;

    case WM_TRAYICON_CALLBACK:
        if (g_pController)
            g_pController->HandleTrayCallback(lParam);
        break;

    case WM_TRIGGER_RECOVERY:
        if (g_pController)
            g_pController->TriggerRecovery();
        break;

    case WM_COMMAND:
        if (g_pController)
        {
            switch (LOWORD(wParam))
            {
            case IDM_TRAY_ENROLL:
                g_pController->EnrollKey();
                break;
            case IDM_TRAY_RESET:
                g_pController->ResetKey();
                break;
            case IDM_TRAY_TOGGLE:
                g_pController->ToggleProtection();
                break;
            case IDM_TRAY_BYPASS:
                g_pController->TriggerRecovery();
                break;
            case IDM_TRAY_EXIT:
                if (MessageBoxW(
                        hWnd,
                        L"Are you sure you want to exit the USB Security Key protection?\n"
                        L"Your workstation will no longer be monitored and locked automatically.",
                        L"Exit USB Security Key",
                        MB_YESNO | MB_ICONWARNING) == IDYES)
                {
                    DestroyWindow(hWnd);
                }
                break;
            }
        }
        break;

    case WM_DESTROY:
        delete g_pController;
        g_pController = nullptr;
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hWnd, message, wParam, lParam);
    }
    return 0;
}