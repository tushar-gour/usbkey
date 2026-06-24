#pragma once

#include <windows.h>

class EnrollmentWizard
{
public:
    // Display the dialog to select and enroll a USB key
    // Returns true if enrollment was completed successfully
    static bool ShowEnrollmentDialog(HWND hParent);

    // Display the recovery code bypass prompt
    // Returns true if a valid recovery code was entered and verified
    static bool ShowRecoveryDialog(HWND hParent);

private:
    static INT_PTR CALLBACK EnrollDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);
    static INT_PTR CALLBACK RecoveryDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);
};

extern HWND g_hActiveRecoveryDlg;
