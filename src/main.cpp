#include "Cli.h"
#include "ServiceRuntime.h"

int wmain(int argc, wchar_t** argv) {
    if (argc > 1) {
        return wss::RunCli(argc, argv);
    }
    return wss::RunService();
}
