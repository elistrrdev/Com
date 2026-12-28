#include "installer/uninstall.h"
#include "installer/wizard.h"
#include "shared/files.h"
#include "shared/version.h"

namespace {

std::vector<std::string> command_line_args() {
    std::vector<std::string> out;
    int count = 0;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 0; i < count; ++i) {
            out.push_back(narrow(argv[i]));
        }
        LocalFree(argv);
    }
    return out;
}

int run(const std::vector<std::string>& args) {
    std::string self = files::self_exe();
    std::string command = args.size() >= 2 ? args[1] : "";
    if (args.size() >= 3 && text::iequals(command, "/uninstall-from")) {
        int code = run_uninstaller(args[2]);
        delete_self_soon(self);
        return code;
    }
    if (text::iequals(command, "/uninstall") || text::iequals(files::file_name(self), version::UNINSTALL_EXE_NAME)) {
        return start_uninstall();
    }
    if (args.size() >= 3 && text::iequals(command, "/update")) {
        int code = Wizard(true, text::parse_u32(args[2]).value_or(0)).run();
        delete_self_soon(self);
        return code;
    }
    return Wizard(false, 0).run();
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    int code = run(command_line_args());
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    ExitProcess(static_cast<UINT>(code));
}