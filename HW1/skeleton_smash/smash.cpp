#include <iostream>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include "Commands.h"
#include "signals.h"
#include <cstring>

int main(int argc, char *argv[])
{
    if (signal(SIGINT, ctrlCHandler) == SIG_ERR)
    {
        Msg.serr("signal");
    }

    // TODO: setup sig alarm handler (timeout bonus)

    struct sigaction sa = {};
    sa.sa_handler = alarmHandler; 
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;

    if (sigaction(SIGALRM, &sa, nullptr) == -1)
    {
        Msg.serr("sigaction");
    }

    SmallShell &smash = SmallShell::getInstance();
    while (true)
    {
        std::cout << smash.getPrompt() << "> ";
        std::string cmd_line;
        std::getline(std::cin, cmd_line);
        smash.executeCommand(cmd_line.c_str());
    }
    return 0;
}