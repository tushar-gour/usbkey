#include "EnrollmentWizard.h"
#include "resource.h"
#include "../core/SecurityManager.h"
#include "../core/HardwareQuery.h"
#include <vector>
#include <string>

// Structure to hold dialog state dynamically without global variables
struct EnrollDialogState
{
    std::vector<USBDeviceInfo> devices;
    bool enrolled = false;
};

void PopulateDrivesList(HWND hDlg, EnrollDialogState* state)
{
    HWND hCombo = GetDlgItem(hDlg, IDC_DRIVE_LIST);
    SendMessageW(hCombo, CB_RESETCONTENT, 0, 0);

    state->devices = HardwareQuery::GetAvailableUSBDevices();

    if (state->devices.empty())
    {
        SendMessageW(hCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"No USB drives detected."));
        SendMessageW(hCombo, CB_SETCURSEL, 0, 0);
        EnableWindow(GetDlgItem(hDlg, IDC_ENROLL_BUTTON), FALSE);
    }
    else
    {
        EnableWindow(GetDlgItem(hDlg, IDC_ENROLL_BUTTON), TRUE);
        for (const auto& dev : state->devices)
        {
            // Format representation: "E:\ - [VolumeLabel] (Vendor Product)"
            std::string label = dev.driveRoot + " - [" + dev.volumeName + "] (" + dev.description + ")";
            
            std::wstring wlabel(label.begin(), label.end());
            SendMessageW(hCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wlabel.c_str()));
        }
        SendMessageW(hCombo, CB_SETCURSEL, 0, 0);
    }
}

bool EnrollmentWizard::ShowEnrollmentDialog(HWND hParent)
{
    INT_PTR res = DialogBoxParamW(
        GetModuleHandle(nullptr),
        MAKEINTRESOURCEW(IDD_ENROLLMENT_WIZARD),
        hParent,
        EnrollDlgProc,
        0
    );
    return res == IDOK;
}

bool EnrollmentWizard::ShowRecoveryDialog(HWND hParent)
{
    INT_PTR res = DialogBoxParamW(
        GetModuleHandle(nullptr),
        MAKEINTRESOURCEW(IDD_RECOVERY_PROMPT),
        hParent,
        RecoveryDlgProc,
        0
    );
    return res == IDOK;
}

INT_PTR CALLBACK EnrollmentWizard::EnrollDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM /*lParam*/)
{
    switch (message)
    {
    case WM_INITDIALOG:
    {
        EnrollDialogState* state = new EnrollDialogState();
        SetWindowLongPtrW(hDlg, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
        PopulateDrivesList(hDlg, state);

        // Pre-populate with a recommended random recovery code
        std::string defaultCode = SecurityManager::GenerateRandomSecret(6).substr(0, 12);
        std::wstring wdefault(defaultCode.begin(), defaultCode.end());
        SetDlgItemTextW(hDlg, IDC_RECOVERY_CODE, wdefault.c_str());

        return TRUE;
    }

    case WM_COMMAND:
    {
        EnrollDialogState* state = reinterpret_cast<EnrollDialogState*>(GetWindowLongPtrW(hDlg, DWLP_USER));
        if (!state)
            return FALSE;

        switch (LOWORD(wParam))
        {
        case IDC_REFRESH_DRIVES:
            PopulateDrivesList(hDlg, state);
            SetDlgItemTextW(hDlg, IDC_STATUS_TEXT, L"Status: Drive list refreshed.");
            break;

        case IDC_ENROLL_BUTTON:
        {
            HWND hCombo = GetDlgItem(hDlg, IDC_DRIVE_LIST);
            int sel = (int)SendMessageW(hCombo, CB_GETCURSEL, 0, 0);
            if (sel != CB_ERR && sel < (int)state->devices.size())
            {
                const auto& dev = state->devices[sel];
                
                // Read custom recovery code
                wchar_t codeBuffer[128] = {0};
                GetDlgItemTextW(hDlg, IDC_RECOVERY_CODE, codeBuffer, 128);
                std::wstring wcode(codeBuffer);

                // Trim whitespaces
                size_t start = wcode.find_first_not_of(L" \t\r\n");
                size_t end = wcode.find_last_not_of(L" \t\r\n");
                std::wstring trimmedCode = (start == std::wstring::npos) ? L"" : wcode.substr(start, end - start + 1);

                if (trimmedCode.size() < 4)
                {
                    MessageBoxW(
                        hDlg,
                        L"The recovery bypass code must be at least 4 characters long.",
                        L"Invalid Bypass Code",
                        MB_OK | MB_ICONERROR
                    );
                    break;
                }

                // Convert to std::string
                std::string recoveryCode;
                recoveryCode.reserve(trimmedCode.size());
                for (wchar_t wc : trimmedCode)
                {
                    recoveryCode.push_back(static_cast<char>(wc));
                }
                
                SetDlgItemTextW(hDlg, IDC_STATUS_TEXT, L"Status: Enrolling key...");
                
                bool success = SecurityManager::GetInstance().EnrollKey(dev.driveRoot, dev.hardwareSerial, recoveryCode);
                if (success)
                {
                    state->enrolled = true;
                    SetDlgItemTextW(hDlg, IDC_STATUS_TEXT, L"Status: Key Enrolled Successfully!");
                    
                    MessageBoxW(
                        hDlg,
                        L"USB key enrolled successfully!\n\n"
                        L"IMPORTANT: Please remember the custom Recovery Bypass Code you created.\n"
                        L"If you lose your USB drive, you will need this code to unlock your PC.",
                        L"Enrollment Complete",
                        MB_OK | MB_ICONINFORMATION
                    );
                }
                else
                {
                    SetDlgItemTextW(hDlg, IDC_STATUS_TEXT, L"Status: Enrollment Failed!");
                    MessageBoxW(
                        hDlg,
                        L"Failed to enroll key on the selected drive. Ensure the drive is writable.",
                        L"Error",
                        MB_OK | MB_ICONERROR
                    );
                }
            }
            break;
        }

        case IDCANCEL:
            EndDialog(hDlg, state->enrolled ? IDOK : IDCANCEL);
            break;
        }
        break;
    }

    case WM_DESTROY:
    {
        EnrollDialogState* state = reinterpret_cast<EnrollDialogState*>(GetWindowLongPtrW(hDlg, DWLP_USER));
        if (state)
        {
            delete state;
            SetWindowLongPtrW(hDlg, DWLP_USER, 0);
        }
        break;
    }
    }
    return FALSE;
}

HWND g_hActiveRecoveryDlg = nullptr;

INT_PTR CALLBACK EnrollmentWizard::RecoveryDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM /*lParam*/)
{
    static int s_countdown = 10;

    switch (message)
    {
    case WM_INITDIALOG:
    {
        g_hActiveRecoveryDlg = hDlg;
        s_countdown = 10;
        
        // Setup countdown timer (1 second interval)
        SetTimer(hDlg, 1, 1000, nullptr);
        
        // Show initial countdown text
        wchar_t textBuffer[256];
        swprintf_s(textBuffer, L"The authorized USB security key is missing.\nWorkstation will lock in %d seconds. Insert key or enter bypass code:", s_countdown);
        SetDlgItemTextW(hDlg, IDC_RECOVERY_PROMPT_TEXT, textBuffer);

        SetFocus(GetDlgItem(hDlg, IDC_BYPASS_CODE_INPUT));
        return FALSE; // Return FALSE because we manually set focus
    }

    case WM_TIMER:
    {
        if (wParam == 1)
        {
            s_countdown--;
            if (s_countdown <= 0)
            {
                KillTimer(hDlg, 1);
                EndDialog(hDlg, IDCANCEL);
            }
            else
            {
                wchar_t textBuffer[256];
                swprintf_s(textBuffer, L"The authorized USB security key is missing.\nWorkstation will lock in %d seconds. Insert key or enter bypass code:", s_countdown);
                SetDlgItemTextW(hDlg, IDC_RECOVERY_PROMPT_TEXT, textBuffer);
            }
        }
        return TRUE;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_BYPASS_BUTTON:
        {
            wchar_t buffer[128] = {0};
            GetDlgItemTextW(hDlg, IDC_BYPASS_CODE_INPUT, buffer, 128);
            
            std::wstring wcode(buffer);
            std::string code;
            code.reserve(wcode.size());
            for (wchar_t wc : wcode)
            {
                code.push_back(static_cast<char>(wc));
            }

            if (SecurityManager::GetInstance().VerifyRecoveryCode(code))
            {
                KillTimer(hDlg, 1);
                SecurityManager::GetInstance().SetEnabled(false);
                MessageBoxW(
                    hDlg,
                    L"Bypass authorized! Key protection is now disabled.\n"
                    L"You can re-enable protection or enroll a new key from the tray menu.",
                    L"Bypass Confirmed",
                    MB_OK | MB_ICONINFORMATION
                );
                EndDialog(hDlg, IDOK);
            }
            else
            {
                MessageBoxW(
                    hDlg,
                    L"Invalid recovery bypass code. Please try again.",
                    L"Verification Failed",
                    MB_OK | MB_ICONERROR
                );
                SetDlgItemTextW(hDlg, IDC_BYPASS_CODE_INPUT, L"");
                SetFocus(GetDlgItem(hDlg, IDC_BYPASS_CODE_INPUT));
            }
            break;
        }

        case IDCANCEL:
            KillTimer(hDlg, 1);
            EndDialog(hDlg, IDCANCEL);
            break;
        }
        break;

    case WM_DESTROY:
        KillTimer(hDlg, 1);
        g_hActiveRecoveryDlg = nullptr;
        break;
    }
    return FALSE;
}
