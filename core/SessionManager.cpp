#include "SessionManager.h"
#include <wtsapi32.h>
#include <iostream>

#pragma comment(lib, "wtsapi32.lib")

SessionManager::SessionManager(HWND hWnd, ISessionEventListener* listener)
    : m_hWnd(hWnd), m_listener(listener)
{
    if (m_hWnd && m_listener)
    {
        // Register to receive session change notifications for this session
        if (!WTSRegisterSessionNotification(m_hWnd, NOTIFY_FOR_THIS_SESSION))
        {
            std::cerr << "[WARNING] SessionManager: WTSRegisterSessionNotification failed: " << GetLastError() << std::endl;
        }
    }
}

SessionManager::~SessionManager()
{
    if (m_hWnd)
    {
        WTSUnRegisterSessionNotification(m_hWnd);
    }
}

void SessionManager::HandleSessionChange(WPARAM wParam, LPARAM /*lParam*/)
{
    if (!m_listener)
        return;

    switch (wParam)
    {
    case WTS_SESSION_LOCK:
        m_listener->OnSessionLock();
        break;
    case WTS_SESSION_UNLOCK:
        m_listener->OnSessionUnlock();
        break;
    }
}

void SessionManager::HandlePowerBroadcast(WPARAM wParam, LPARAM /*lParam*/)
{
    if (!m_listener)
        return;

    switch (wParam)
    {
    case PBT_APMRESUMEAUTOMATIC:
    case PBT_APMRESUMESUSPEND:
        std::cout << "[INFO] SessionManager: System waking up from sleep/suspend" << std::endl;
        m_listener->OnSystemResume();
        break;
    }
}
