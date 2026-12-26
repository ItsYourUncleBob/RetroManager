// RetroImageTool: a console program that reads a Batocera disk image in place (see Docs/Design/ImageTool.md). All of the work is in
// ImageToolRunner; this file only brings the arguments and the console to it.
#include <atomic>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolRunner.h"
#include "StringUtil.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

namespace
{

// Set by Ctrl+C (or Ctrl+Break, or closing the console): the running command stops after the block it is on.
std::atomic<bool> g_cancel{false};

#ifdef _WIN32
BOOL WINAPI ConsoleHandler(DWORD event)
{
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT || event == CTRL_CLOSE_EVENT)
    {
        g_cancel.store(true);
        // Gives the command time to remove its partial file before the system ends the process on a close.
        if (event == CTRL_CLOSE_EVENT)
            Sleep(4000);
        return TRUE;
    }
    return FALSE;
}
#endif

int Run(std::vector<std::string> arguments)
{
    std::ios::sync_with_stdio(false);
    RetroManager::ImageToolContext context(std::cout, std::cerr, std::cin, &g_cancel);
    return RetroManager::ImageToolRunner::Run(arguments, context);
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
{
    // Bytes go out and come in unchanged (no CR LF translation, no code page): the output is UTF-8 whatever the console uses.
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCtrlHandler(ConsoleHandler, TRUE);
    std::vector<std::string> arguments;
    for (int i = 1; i < argc; ++i)
        arguments.push_back(GenericData::StringUtil::FromWide(argv[i]));
    return Run(std::move(arguments));
}
#else
int main(int argc, char** argv)
{
    std::vector<std::string> arguments(argv + 1, argv + argc);
    return Run(std::move(arguments));
}
#endif
