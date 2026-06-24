#pragma once

#include <windows.h>

class ISessionEventListener
{
public:
    virtual ~ISessionEventListener() = default;
    virtual void OnSessionLock() = 0;
    virtual void OnSessionUnlock() = 0;
    virtual void OnSystemResume() = 0;
};

class SessionManager
{
public:
    SessionManager(HWND hWnd, ISessionEventListener* listener);
    ~SessionManager();

    // Process WM_WTSSESSION_CHANGE window message
    void HandleSessionChange(WPARAM wParam, LPARAM lParam);

    // Process WM_POWERBROADCAST window message
    void HandlePowerBroadcast(WPARAM wParam, LPARAM lParam);

private:
    HWND m_hWnd;
    ISessionEventListener* m_listener;
};
