// ContentShell.cpp — ver ContentShell.h.
#include "Content/ContentShell.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <string>

#include "String/Text.h"

namespace Faro::Editor
{
    bool RunConfirmDialog(HWND Owner, const FConfirmDesc& Desc)
    {
        const std::wstring Title = Desc.Title.ToWide();
        const std::wstring Question = Desc.Question.ToWide();
        const std::wstring Details = Desc.Details.ToWide();
        const std::wstring Accept = Desc.Accept.ToWide();
        const std::wstring Cancel = FARO_TEXT("Editor", "ImportarCancelar", "Cancelar").ToString().ToWide();
        const TASKDIALOG_BUTTON Buttons[2] = {{IDOK, Accept.c_str()}, {IDCANCEL, Cancel.c_str()}};
        TASKDIALOGCONFIG Config = {};
        Config.cbSize = sizeof(Config);
        Config.hwndParent = Owner;
        Config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
        Config.pszWindowTitle = Title.c_str();
        Config.pszMainIcon = Desc.bWarning ? TD_WARNING_ICON : nullptr;
        Config.pszMainInstruction = Question.c_str();
        Config.pszContent = Details.c_str();
        Config.cButtons = 2;
        Config.pButtons = Buttons;
        Config.nDefaultButton = IDCANCEL;
        int Pressed = IDCANCEL;
        return SUCCEEDED(TaskDialogIndirect(&Config, &Pressed, nullptr, nullptr)) && Pressed == IDOK;
    }

    bool MoveToRecycleBin(HWND Owner, const std::vector<std::filesystem::path>& Paths)
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IFileOperation> Operation;
        // WANTNUKEWARNING: sin Papelera (una unidad de red), pregunta en vez de borrar del todo en silencio.
        constexpr DWORD Flags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT | FOF_NOERRORUI | FOFX_RECYCLEONDELETE;
        if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&Operation))) ||
            FAILED(Operation->SetOperationFlags(Flags)) || FAILED(Operation->SetOwnerWindow(Owner)))
        {
            return false;
        }
        for (const std::filesystem::path& Path : Paths)
        {
            ComPtr<IShellItem> Item;
            // El shell no admite barras normales en la ruta.
            const std::wstring Native = std::filesystem::path(Path).make_preferred().wstring();
            if (FAILED(SHCreateItemFromParsingName(Native.c_str(), nullptr, IID_PPV_ARGS(&Item))) || FAILED(Operation->DeleteItem(Item.Get(), nullptr)))
            {
                return false;
            }
        }
        BOOL bAborted = FALSE;
        return SUCCEEDED(Operation->PerformOperations()) && SUCCEEDED(Operation->GetAnyOperationsAborted(&bAborted)) && !bAborted;
    }
}
