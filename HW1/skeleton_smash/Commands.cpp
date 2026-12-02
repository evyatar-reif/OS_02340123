#include <regex>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <unordered_set>
#include <unistd.h>
#include <cstdlib>
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <vector>
#include <sstream>
#include <sys/wait.h>
#include <iomanip>
#include "Commands.h"
#include "signals.h"
#include <limits.h>
#include <signal.h>
#include <ostream>
// Bonus additons:
#include <ctime>
// Bonus additions end

using namespace std;

const MessageReporter Msg;

void MessageReporter::serr(const char *operation) const
{
    const int errorNumber = errno;
    const std::string message = std::string("smash error: ") + operation + " failed";
    errno = errorNumber;
    std::perror(message.c_str());
}

void MessageReporter::rerr(const char *message) const
{
    std::cerr << "smash error: " << message << std::endl;
}

void MessageReporter::smsg(const char *message) const
{
    std::cout << "smash: " << message << std::endl;
}

void MessageReporter::msg(const char *message) const
{
    std::cout << message << std::endl;
}

const std::string WHITESPACE = " \n\r\t\f\v";
const std::string INVALID_PATH = "-1";
static const unordered_set<std::string> RESERVED_KEYWORDS = {
    "chprompt",
    "showpid",
    "pwd",
    "cd",
    "jobs",
    "fg",
    "quit",
    "kill",
    "alias",
    "unalias",
    "unsetenv",
    "getfiletype",
    "du",
    "whoami",
    "timeout",
};

const char STAR = '*';
const char QMARK = '?';

static bool isOnlyDigits(const std::string &value)
{
    return !value.empty() && value.find_first_not_of("0123456789") == std::string::npos;
}

#if 0
#define FUNC_ENTRY() \
    cout << __PRETTY_FUNCTION__ << " --> " << endl;

#define FUNC_EXIT() \
    cout << __PRETTY_FUNCTION__ << " <-- " << endl;
#else
#define FUNC_ENTRY()
#define FUNC_EXIT()
#endif

string _ltrim(const std::string &s)
{
    size_t start = s.find_first_not_of(WHITESPACE);
    return (start == std::string::npos) ? "" : s.substr(start);
}

string _rtrim(const std::string &s)
{
    size_t end = s.find_last_not_of(WHITESPACE);
    return (end == std::string::npos) ? "" : s.substr(0, end + 1);
}

string _trim(const std::string &s)
{
    return _rtrim(_ltrim(s));
}

int _parseCommandLine(const char *cmd_line, char **args)
{
    FUNC_ENTRY()
    int i = 0;
    std::istringstream iss(_trim(string(cmd_line)).c_str());
    for (std::string s; iss >> s;)
    {
        args[i] = (char *)malloc(s.length() + 1);
        std::memset(args[i], 0, s.length() + 1);
        std::strcpy(args[i], s.c_str());
        args[++i] = NULL;
    }
    return i;
    FUNC_EXIT()
}

bool _isBackgroundCommand(const char *cmd_line)
{
    const string str(cmd_line);
    return str[str.find_last_not_of(WHITESPACE)] == '&';
}

void _removeBackgroundSign(char *cmd_line)
{
    const string str(cmd_line);
    // find last character other than spaces
    const auto idx = str.find_last_not_of(WHITESPACE);
    // if all characters are spaces then return
    if (idx == string::npos)
    {
        return;
    }
    // if the command line does not end with & then return
    if (cmd_line[idx] != '&')
    {
        return;
    }
    cmd_line[idx] = '\0';
}

// TODO: Add your implementation for classes in Commands.h

Command::Command(const char *cmd_line) : m_cmdLine(cmd_line) {}

const std::string &Command::getCmdLine() const
{
    return m_cmdLine;
}

BuiltInCommand::BuiltInCommand(const char *cmd_line)
    : Command(cmd_line) {}

SmallShell::SmallShell() : m_prompt("smash"), m_lastPwd(INVALID_PATH),
                           m_jobsList(), m_aliases(), m_fgPid(-1) {}

SmallShell::~SmallShell()
{
}

void SmallShell::addJob(const std::string &cmdLine, pid_t pid, bool isStopped)
{
    m_jobsList.addJob(cmdLine, pid, isStopped);
}

void SmallShell::printAlias(const std::pair<std::string, std::string> &alias) const
{
    const std::string line = alias.first + "='" + alias.second + "'";
    Msg.msg(line.c_str());
}

void SmallShell::printAllAliases() const
{
    for (const auto &alias : m_aliases)
    {
        printAlias(alias);
    }
}

const std::pair<std::string, std::string> *SmallShell::findAlias(const std::string &name) const
{
    for (const auto &alias : m_aliases)
    {
        if (alias.first == name)
        {
            return &alias;
        }
    }
    return nullptr;
}

bool SmallShell::addAlias(const std::string &name, const std::string &command)
{
    if (RESERVED_KEYWORDS.count(name) != 0 || findAlias(name) != nullptr)
    {
        return false;
    }
    m_aliases.emplace_back(name, command);
    return true;
}

bool SmallShell::removeAlias(const std::string &name)
{
    for (auto alias = m_aliases.begin(); alias != m_aliases.end(); ++alias)
    {
        if (alias->first == name)
        {
            m_aliases.erase(alias);
            return true;
        }
    }
    return false;
}

void SmallShell::setPrompt(const std::string &newPrompt)
{
    m_prompt = newPrompt;
}
std::string SmallShell::getPrompt() const
{
    return m_prompt;
}

void SmallShell::setLastPwd(const std::string &newLastPwd)
{
    m_lastPwd = newLastPwd;
}
std::string SmallShell::getLastPwd() const
{
    return m_lastPwd;
}

void SmallShell::setFgPid(pid_t pid)
{
    m_fgPid = pid;
}

pid_t SmallShell::getFgPid() const
{
    return m_fgPid;
}

/**
 * Creates and returns a pointer to Command class which matches the given command line (cmd_line)
 */
Command *SmallShell::CreateCommand(const char *cmd_line)
{
    std::string cmd_s = _trim(string(cmd_line));
    bool isBackground = !cmd_s.empty() && cmd_s.back() == '&';
    if (isBackground)
    {
        cmd_s.pop_back();
        cmd_s = _rtrim(cmd_s);
    }
    if (cmd_s.empty())
    {
        return nullptr;
    }
    std::string firstWord = cmd_s.substr(0, cmd_s.find_first_of(WHITESPACE + ">|"));

    if (auto *alias = findAlias(firstWord))
    {
        cmd_s.replace(0, firstWord.size(), alias->second);
        cmd_s = _trim(cmd_s);
        if (!cmd_s.empty() && cmd_s.back() == '&')
        {
            isBackground = true;
            cmd_s.pop_back();
            cmd_s = _rtrim(cmd_s);
        }
        if (cmd_s.empty())
        {
            return nullptr;
        }
        firstWord = cmd_s.substr(0, cmd_s.find_first_of(WHITESPACE));
    }
    if (firstWord == "alias")
    {
        size_t next = cmd_s.find_first_not_of(WHITESPACE, firstWord.size());
        if (next == std::string::npos ||
            (cmd_s[next] != '>' && cmd_s[next] != '|'))
        {
            return new AliasCommand(cmd_s.c_str());
        }
    }

    if (cmd_s.find('|') != std::string::npos)
    {
        return new PipeCommand(cmd_s.c_str());
    }

    if (cmd_s.find('>') != std::string::npos)
    {
        return new RedirectionCommand(cmd_s.c_str());
    }

    if (firstWord.compare("chprompt") == 0)
    {
        return new ChPromptCommand(cmd_s.c_str());
    }
    else if (firstWord.compare("showpid") == 0)
    {
        return new ShowPidCommand(cmd_s.c_str());
    }
    else if (firstWord.compare("pwd") == 0)
    {
        return new PwdCommand(cmd_s.c_str());
    }
    else if (firstWord.compare("cd") == 0)
    {
        return new ChangeDirCommand(cmd_s.c_str(), SmallShell::getLastPwd());
    }
    else if (firstWord.compare("jobs") == 0)
    {
        return new JobsCommand(cmd_s.c_str(), &m_jobsList);
    }
    else if (firstWord.compare("fg") == 0)
    {
        // asked in piazza - what happens if a SIGSTOP is sent to a background command,
        // then it's brought to the foreground by fg? MUST CHECK BEFORE SUBMISSION
        return new ForegroundCommand(cmd_s.c_str(), &m_jobsList);
    }
    else if (firstWord.compare("quit") == 0)
    {
        return new QuitCommand(cmd_s.c_str(), &m_jobsList);
    }
    else if (firstWord.compare("kill") == 0)
    {
        return new KillCommand(cmd_s.c_str(), &m_jobsList);
    }
    else if (firstWord == "unalias")
    {
        return new UnAliasCommand(cmd_s.c_str());
    }
    else if (firstWord == "unsetenv")
    {
        return new UnSetEnvCommand(cmd_s.c_str());
    }
    else if (firstWord == "getfiletype")
    {
        return new GetFileTypeCommand(cmd_s.c_str());
    }
    else if (firstWord == "du")
    {
        return new DiskUsageCommand(cmd_s.c_str());
    }
    else if (firstWord == "whoami")
    {
        return new WhoAmICommand(cmd_s.c_str());
    }
    // Bonus additions:
    else if (firstWord == "timeout")
    {
        return new TimeoutCommand(cmd_line, cmd_s.c_str(), isBackground);
    }
    // end of bonus additions

    return new ExternalCommand(cmd_line, cmd_s.c_str(), isBackground);
}

void SmallShell::executeCommand(const char *cmd_line, bool alreadyForked)
{
    m_jobsList.removeFinishedJobs();
    Command *cmd = CreateCommand(cmd_line);
    if (cmd == nullptr)
    {
        return;
    }
    if (alreadyForked)
    {
        auto *external = dynamic_cast<ExternalCommand *>(cmd);
        if (external != nullptr)
        {
            external->executeInCurrentProcess();
        }
    }
    cmd->execute();
    reportCtrlCKillError();
    delete cmd;
}

// ------- ChPrompt --------------
ChPromptCommand::ChPromptCommand(const char *cmd_line)
    : BuiltInCommand(cmd_line), m_newPrompt("smash")
{
    std::istringstream input(cmd_line);
    std::string commandName;
    input >> commandName;
    input >> m_newPrompt;
}

void ChPromptCommand::execute()
{
    SmallShell::getInstance().setPrompt(m_newPrompt);
}

// ------- ShowPidCommand --------------

ShowPidCommand::ShowPidCommand(const char *cmd_line) : BuiltInCommand(cmd_line) {}

void ShowPidCommand::execute()
{
    std::cout << "smash pid is " << getpid() << std::endl;
}

// ------- PwdCommand --------------

PwdCommand::PwdCommand(const char *cmd_line) : BuiltInCommand(cmd_line) {}

std::string SmallShell::getCwd() const
{
    char buffer[PATH_MAX];
    if (getcwd(buffer, PATH_MAX) != nullptr)
    {
        std::string path(buffer);
        return path;
    }
    Msg.serr("getcwd");
    return INVALID_PATH;
}

void PwdCommand::execute()
{
    std::string cwd = SmallShell::getInstance().getCwd();
    if (cwd != INVALID_PATH)
    {
        std::cout << cwd << std::endl;
        return;
    }
}

// ------- ChangeDirCommand --------------

ChangeDirCommand::ChangeDirCommand(const char *cmd_line, const std::string &lastPwd) : BuiltInCommand(cmd_line), m_type(ChangeDirCommand::ChangeDirType::NOOP), m_path(INVALID_PATH)
{
    std::istringstream input(cmd_line);
    std::string commandName;
    std::string firstArg, secondArg;

    input >> commandName;
    if (input >> firstArg)
    {
        m_type = ChangeDirCommand::ChangeDirType::PATH;
    }
    if (input >> secondArg)
    {
        Msg.rerr("cd: too many arguments");
        m_type = ChangeDirCommand::ChangeDirType::NOOP;
        return;
    }

    if (firstArg == "..")
    {
        m_type = ChangeDirCommand::ChangeDirType::DOTDOT;
        m_path = "..";
    }
    else if (firstArg == "-")
    {
        m_type = ChangeDirCommand::ChangeDirType::DASH;
        m_path = lastPwd;
    }

    if (m_type == ChangeDirCommand::ChangeDirType::DASH && lastPwd == INVALID_PATH)
    {
        Msg.rerr("cd: OLDPWD not set");
        m_type = ChangeDirCommand::ChangeDirType::NOOP;
        return;
    }

    if (m_type == ChangeDirCommand::ChangeDirType::PATH)
    {
        m_path = firstArg;
    }
}

void ChangeDirCommand::execute()
{
    if (m_type == ChangeDirCommand::ChangeDirType::NOOP)
    {
        return;
    }

    std::string cwd = SmallShell::getInstance().getCwd();
    if (cwd == INVALID_PATH)
    {
        return;
    }
    if (chdir(m_path.c_str()) != 0)
    {
        Msg.serr("chdir");
        return;
    }

    SmallShell::getInstance().setLastPwd(cwd);
}

// ------- ExternalCommand --------------

bool ExternalCommand::checkIsComplexCommand(const char *cmd_line) const
{
    if (std::strchr(cmd_line, QMARK) != nullptr || std::strchr(cmd_line, STAR) != nullptr)
    {
        return true;
    }
    return false;
}

ExternalCommand::ExternalCommand(const char *cmd_line, const char *exec_line, bool isBackground)
    : Command(cmd_line), m_args(), m_isBackground(isBackground)
{
    if (checkIsComplexCommand(exec_line))
    {
        m_bashCommand = exec_line;
        m_args[0] = const_cast<char *>("/bin/bash");
        m_args[1] = const_cast<char *>("-c");
        m_args[2] = &m_bashCommand[0];
        m_args[3] = nullptr;
    }
    else
    {
        _parseCommandLine(exec_line, m_args);
    }
}

void ExternalCommand::executeInCurrentProcess()
{
    execvp(m_args[0], m_args);
    Msg.serr("execvp");
    exit(1);
}

void ExternalCommand::execute()
{
    pid_t pid = fork();
    if (pid == 0)
    {
        if (setpgrp() == -1)
        {
            Msg.serr("setpgrp");
            exit(1);
        }
        executeInCurrentProcess();
    }
    else if (pid == -1)
    {
        Msg.serr("fork");
        return;
    }
    else
    {
        if (m_isBackground)
        {
            SmallShell::getInstance().addJob(getCmdLine(), pid);
            return;
        }

        SmallShell::getInstance().setFgPid(pid);
        pid_t result;
        do
        {
            result = waitpid(pid, nullptr, 0);
        } while (result == -1 && errno == EINTR);
        SmallShell::getInstance().setFgPid(-1);

        if (result == -1)
        {
            Msg.serr("waitpid");
        }
    }
}

// ------- JobList --------------

JobsList::JobEntry::JobEntry(int jid, pid_t pid, const std::string &cmdLine, bool isStopped)
    : m_jid(jid), m_pid(pid), m_cmdLine(cmdLine), m_isStopped(isStopped) {}

int JobsList::JobEntry::getJobId() const
{
    return m_jid;
}

pid_t JobsList::JobEntry::getPid() const
{
    return m_pid;
}

const std::string &JobsList::JobEntry::getCmdLine() const
{
    return m_cmdLine;
}

bool JobsList::JobEntry::isStopped() const
{
    return m_isStopped;
}

void JobsList::JobEntry::setStopped(bool isStopped)
{
    m_isStopped = isStopped;
}

std::ostream &operator<<(std::ostream &out, const JobsList::JobEntry &job)
{
    return out << '[' << job.getJobId() << "] " << job.getCmdLine();
}

JobsList::JobsList() : m_ownerPid(getpid()), m_currentJid(0), m_jobs() {}

JobsList::~JobsList() = default;

void JobsList::addJob(const std::string &cmdLine, pid_t pid, bool isStopped)
{
    removeFinishedJobs();
    m_jobs.emplace_back(m_currentJid + 1, pid, cmdLine, isStopped);
    updateCurrentJobId();
}

void JobsList::updateCurrentJobId()
{
    if (m_jobs.empty())
    {
        m_currentJid = 0;
        return;
    }
    int currentMax = 0;
    for (JobEntry &job : m_jobs)
    {
        currentMax = std::max(currentMax, job.getJobId());
    }
    m_currentJid = currentMax;
}

void JobsList::printJobsList()
{
    removeFinishedJobs();
    for (const JobEntry &job : m_jobs)
    {
        std::cout << job << '\n';
    }
}

JobsCommand::JobsCommand(const char *cmd_line, JobsList *jobs)
    : BuiltInCommand(cmd_line), m_jobs(jobs) {}

void JobsCommand::execute()
{
    m_jobs->printJobsList();
}

void JobsList::removeJobById(int jobId)
{
    if (jobId <= 0)
    {
        return;
    }

    for (auto it = m_jobs.begin(); it != m_jobs.end(); ++it)
    {
        if (it->getJobId() == jobId)
        {
            m_jobs.erase(it);
            updateCurrentJobId();
            return;
        }
    }
}

void JobsList::removeFinishedJobs()
{
    if (getpid() != m_ownerPid)
    {
        return;
    }

    for (std::size_t index = 0; index < m_jobs.size();)
    {
        JobEntry &job = m_jobs[index];
        int status;
        pid_t result;
        do
        {
            result = waitpid(job.getPid(), &status, WNOHANG | WUNTRACED);
        } while (result == -1 && errno == EINTR);

        if (result == -1)
        {
            const int waitError = errno;
            Msg.serr("waitpid");
            if (waitError == ECHILD)
            {
                pid_t curr_pid = job.getPid();
                removeJobById(job.getJobId());
                TimeoutCommand::removeTimedCommand(curr_pid);
                continue;
            }
        }
        if (result > 0)
        {
            if (WIFEXITED(status) || WIFSIGNALED(status))
            {
                pid_t curr_pid = job.getPid();
                removeJobById(job.getJobId());
                TimeoutCommand::removeTimedCommand(curr_pid);
                continue;
            }
            if (WIFSTOPPED(status))
            {
                job.setStopped(true);
            }
        }
        ++index;
    }
}

JobsList::JobEntry *JobsList::getJobById(const int jid)
{
    for (JobEntry &job : m_jobs)
    {
        if (job.getJobId() == jid)
        {
            return &job;
        }
    }
    return nullptr;
}

// ------- ForegroundCommand --------------

JobsList::JobEntry *JobsList::getMaxJob()
{
    JobEntry *maxJob = nullptr;
    for (JobEntry &job : m_jobs)
    {
        if (maxJob == nullptr || job.getJobId() > maxJob->getJobId())
        {
            maxJob = &job;
        }
    }
    return maxJob;
}

ForegroundCommand::ForegroundCommand(const char *cmd_line, JobsList *jobs)
    : BuiltInCommand(cmd_line), m_jid(-1), m_foundJob(nullptr), m_jobs(jobs)
{
    // ASKED A QUESTION IN THE PIAZZA ABOUT THE ERROR MESSAGES - DO NOT SUBMIT WITHOUT MAKING SURE IT FITS THE GIVEN ANSWER
    std::istringstream input(cmd_line);
    std::string commandName, jobArgument, extraArgument;
    input >> commandName;
    if (!(input >> jobArgument))
    {
        // maximal job will always be the last one
        m_foundJob = m_jobs->getMaxJob();
        if (m_foundJob == nullptr)
        {
            Msg.rerr("fg: jobs list is empty");
        }
        return;
    }

    std::istringstream jid(jobArgument);
    if ((input >> extraArgument) ||
        !isOnlyDigits(jobArgument) ||
        !(jid >> m_jid))
    {
        Msg.rerr("fg: invalid arguments");
        return;
    }

    m_foundJob = m_jobs->getJobById(m_jid);

    if (m_foundJob == nullptr)
    {
        std::string message = "fg: job-id " + std::to_string(m_jid) + " does not exist";
        Msg.rerr(message.c_str());
    }
}

void ForegroundCommand::execute()
{
    if (m_foundJob == nullptr)
    {
        return;
    }
    // wait for command to finish - moved to foreground.
    pid_t pid = m_foundJob->getPid();
    pid_t result;

    std::cout << m_foundJob->getCmdLine() << " " << m_foundJob->getPid() << std::endl;
    m_jobs->removeJobById(m_foundJob->getJobId());

    SmallShell::getInstance().setFgPid(pid);
    do
    {
        result = waitpid(pid, nullptr, 0);
    } while (result == -1 && errno == EINTR);
    // Bonus addition:
    TimeoutCommand::removeTimedCommand(pid);
    // end bonus addition
    SmallShell::getInstance().setFgPid(-1);

    if (result == -1)
    {
        Msg.serr("waitpid");
    }
}

// ------- QuitCommand --------------

QuitCommand::QuitCommand(const char *cmd_line, JobsList *jobs) : BuiltInCommand(cmd_line), m_isKill(false), m_jobs(jobs)
{
    std::istringstream input(cmd_line);
    std::string commandName, killArgument;
    input >> commandName;

    m_isKill = ((input >> killArgument) && killArgument == "kill");
}

void QuitCommand::execute()
{
    if (m_isKill)
    {
        m_jobs->killAllJobs();
    }

    std::exit(0);
}

int JobsList::getSize() const
{
    return static_cast<int>(m_jobs.size());
}

void JobsList::killAllJobs()
{
    const std::string msg = "sending SIGKILL signal to " + std::to_string(m_jobs.size()) + " jobs:";
    Msg.smsg(msg.c_str());

    for (JobEntry &job : m_jobs)
    {
        const std::string jobMsg = std::to_string(job.getPid()) + ": " + job.getCmdLine();
        Msg.msg(jobMsg.c_str());
        if (kill(job.getPid(), SIGKILL) == -1)
        {
            Msg.serr("kill");
        }
    }
    updateCurrentJobId();
}

// ------- KillCommand --------------

KillCommand::KillCommand(const char *cmd_line, JobsList *jobs) : BuiltInCommand(cmd_line), m_jid(-1), m_foundJob(nullptr), m_jobs(jobs), m_signal(-1)
{
    std::istringstream input(cmd_line);
    std::string commandName, jobArgument, signalArgument, extraArgument;
    if (!(input >> commandName >> signalArgument >> jobArgument) ||
        (input >> extraArgument) || signalArgument.size() < 2 || signalArgument.front() != '-')
    {
        Msg.rerr("kill: invalid arguments");
        return;
    }

    std::istringstream jid(jobArgument);
    const std::string signalDigits = signalArgument.substr(1);
    std::istringstream signal(signalDigits);
    if (!isOnlyDigits(signalDigits) || !isOnlyDigits(jobArgument) ||
        !(signal >> m_signal) || !(jid >> m_jid))
    {
        Msg.rerr("kill: invalid arguments");
        return;
    }

    m_foundJob = m_jobs->getJobById(m_jid);

    if (m_foundJob == nullptr)
    {
        std::string message = "kill: job-id " + std::to_string(m_jid) + " does not exist";
        Msg.rerr(message.c_str());
    }
}

void KillCommand::execute()
{
    if (m_foundJob == nullptr)
    {
        return;
    }

    if (kill(m_foundJob->getPid(), m_signal) == -1)
    {
        Msg.serr("kill");
        return;
    }
    const std::string jobMsg = "signal number " + std::to_string(m_signal) + " was sent to pid " + std::to_string(m_foundJob->getPid());
    Msg.msg(jobMsg.c_str());
}

// ------- AliasCommand --------------

AliasCommand::AliasCommand(const char *cmd_line) : BuiltInCommand(cmd_line), m_alias(""), m_command(""), m_isBlank(false)
{
    const std::string command = _trim(cmd_line);
    if (command == "alias")
    {
        m_isBlank = true;
        return;
    }

    static const std::regex pattern(R"(^alias ([a-zA-Z0-9_]+)='([^']*)'$)");
    std::smatch match;
    if (!std::regex_match(command, match, pattern))
    {
        Msg.rerr("alias: invalid alias format");
        return;
    }

    m_alias = match[1].str();
    m_command = match[2].str();
}

void AliasCommand::execute()
{
    if (m_isBlank)
    {
        SmallShell::getInstance().printAllAliases();
        return;
    }

    if (!m_alias.empty() && !SmallShell::getInstance().addAlias(m_alias, m_command))
    {
        const std::string message = "alias: " + m_alias + " already exists or is a reserved command";
        Msg.rerr(message.c_str());
    }
}

// ------- UnAliasCommand --------------

UnAliasCommand::UnAliasCommand(const char *cmd_line) : BuiltInCommand(cmd_line)
{
    std::istringstream input(cmd_line);
    std::string commandName;
    input >> commandName;
    std::string alias;
    while (input >> alias)
    {
        m_aliases.push_back(alias);
    }

    if (m_aliases.empty())
    {
        Msg.rerr("unalias: not enough arguments");
    }
}

void UnAliasCommand::execute()
{
    if (m_aliases.empty())
    {
        return;
    }

    for (std::string &alias : m_aliases)
    {
        if (!SmallShell::getInstance().removeAlias(alias))
        {
            // unalias: <name> alias does not exist
            const std::string message = "unalias: " + alias + " alias does not exist";
            Msg.rerr(message.c_str());
            return;
        }
    }
}

// ------- UnSetEnvCommand --------------

UnSetEnvCommand::UnSetEnvCommand(const char *cmd_line) : BuiltInCommand(cmd_line), m_variables()
{
    std::istringstream input(cmd_line);
    std::string commandName;
    input >> commandName;

    for (std::string variable; input >> variable;)
    {
        m_variables.push_back(variable);
    }

    if (m_variables.empty())
    {
        Msg.rerr("unsetenv: not enough arguments");
    }
}

void UnSetEnvCommand::execute()
{
    if (m_variables.empty())
    {
        return;
    }

    const std::string path = "/proc/" + std::to_string(getpid()) + "/environ";
    const int envFd = open(path.c_str(), O_RDONLY);
    if (envFd == -1)
    {
        Msg.serr("open");
        return;
    }

    std::string environment;
    char buffer[4096];
    for (;;)
    {
        const ssize_t bytesRead = read(envFd, buffer, sizeof(buffer));
        if (bytesRead == 0)
        {
            break;
        }
        if (bytesRead == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            Msg.serr("read");
            if (close(envFd) == -1)
            {
                Msg.serr("close");
            }
            return;
        }
        environment.append(buffer, static_cast<std::size_t>(bytesRead));
    }
    if (close(envFd) == -1)
    {
        Msg.serr("close");
        return;
    }

    std::unordered_set<std::string> environmentNames;
    std::istringstream entries(environment);
    for (std::string entry; std::getline(entries, entry, '\0');)
    {
        const auto equals = entry.find('=');
        if (equals != std::string::npos)
        {
            environmentNames.insert(entry.substr(0, equals));
        }
    }

    for (const std::string &variable : m_variables)
    {
        if (environmentNames.erase(variable) == 0)
        {
            const std::string message = "unsetenv: " + variable + " does not exist";
            Msg.rerr(message.c_str());
            return;
        }

        const std::string prefix = variable + '=';
        char **destination = __environ;
        for (char **source = __environ; source != nullptr && *source != nullptr; ++source)
        {
            if (std::strncmp(*source, prefix.c_str(), prefix.size()) != 0)
            {
                *destination++ = *source;
            }
        }
        if (destination != nullptr)
        {
            *destination = nullptr;
        }
    }
}

// ------- GetFileTypeCommand --------------

GetFileTypeCommand::GetFileTypeCommand(const char *cmd_line) : BuiltInCommand(cmd_line), m_fileName("")
{
    std::istringstream input(cmd_line);
    std::string commandName, fileName, extraArgument;
    input >> commandName;

    if (!(input >> fileName) || input >> extraArgument)
    {
        Msg.rerr("getfiletype: invalid arguments");
        return;
    }

    m_fileName = fileName;
}

void GetFileTypeCommand::execute()
{
    if (m_fileName == "")
    {
        return;
    }

    struct stat sb;
    if (lstat(m_fileName.c_str(), &sb) == -1)
    {
        Msg.serr("lstat");
        return;
    }

    std::string fileType;

    switch (sb.st_mode & S_IFMT)
    {
    case S_IFBLK:
        fileType = "block device";
        break;
    case S_IFCHR:
        fileType = "character device";
        break;
    case S_IFDIR:
        fileType = "directory";
        break;
    case S_IFIFO:
        fileType = "FIFO";
        break;
    case S_IFLNK:
        fileType = "symbolic link";
        break;
    case S_IFREG:
        fileType = "regular file";
        break;
    case S_IFSOCK:
        fileType = "socket";
        break;
    default:
        fileType = "unknown";
        break;
    }

    if (fileType == "unknown")
    {
        Msg.rerr("getfiletype: unknown file type");
        return;
    }

    off_t sizeInBytes = sb.st_size;

    const std::string message = m_fileName + "'s type is \"" + fileType + "\" and takes up " + std::to_string(sizeInBytes) + " bytes";
    Msg.msg(message.c_str());
};

// ------- DiskUsageCommand --------------

struct linux_dirent64
{
    ino64_t d_ino;
    off64_t d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[1];
};

off_t getSizeInBytes(const std::string &fileName)
{
    struct stat sb;
    if (lstat(fileName.c_str(), &sb) == -1)
    {
        Msg.serr("lstat");
        return -1;
    }

    off_t totalSize = sb.st_blocks * 512;

    if (!S_ISDIR(sb.st_mode))
    {
        return totalSize;
    }

    // this is a directory - need to handle
    int fd = open(fileName.c_str(), O_RDONLY | O_DIRECTORY);
    if (fd == -1)
    {
        Msg.serr("open");
        return -1;
    }

    alignas(linux_dirent64) char buffer[4096];

    while (true)
    {
        long bytesRead = syscall(SYS_getdents64, fd, buffer, sizeof(buffer));

        if (bytesRead == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            Msg.serr("getdents64");
            if (close(fd) == -1)
            {
                Msg.serr("close");
                return -1;
            }
            return -1;
        }

        if (bytesRead == 0)
        {
            break;
        }

        for (long offset = 0; offset < bytesRead;)
        {
            const auto *entry =
                reinterpret_cast<const linux_dirent64 *>(buffer + offset);

            offset += entry->d_reclen;

            if (strcmp(entry->d_name, ".") == 0 ||
                strcmp(entry->d_name, "..") == 0)
            {
                continue;
            }

            std::string childPath = fileName + "/" + entry->d_name;
            off_t childSize = getSizeInBytes(childPath);

            if (childSize == -1)
            {
                if (close(fd) == -1)
                {
                    Msg.serr("close");
                    return -1;
                }
                return -1;
            }

            totalSize += childSize;
        }
    }

    if (close(fd) == -1)
    {
        Msg.serr("close");
        return -1;
    }

    return totalSize;
}

DiskUsageCommand::DiskUsageCommand(const char *cmd_line) : Command(cmd_line), m_path("")
{
    std::istringstream input(cmd_line);
    std::string commandName, path, extraArgument;
    input >> commandName;

    if (!(input >> path))
    {
        m_path = ".";
        return;
    }

    if (input >> extraArgument)
    {
        Msg.rerr("du: too many arguments");
        return;
    }
    m_path = path;
}

void DiskUsageCommand::execute()
{
    if (m_path == "")
    {
        return;
    }

    off_t totalSizeInBytes = getSizeInBytes(m_path); // we can assume the path is legal

    if (totalSizeInBytes < 0)
    {
        return;
    }

    // ASKED IN PIAZZA ABOUT HANDLING HARDLINKS - DO NOT SUBMIT WITHOUT REVIEWING

    off_t totalSizeInKB = (totalSizeInBytes + 1023) / 1024;
    const std::string message = "Total disk usage: " + std::to_string(totalSizeInKB) + " KB";
    Msg.msg(message.c_str());
}

// ------- WhoAmICommand --------------

WhoAmICommand::WhoAmICommand(const char *cmd_line) : Command(cmd_line) {}

void WhoAmICommand::execute()
{
    const uid_t currentUid = getuid();
    int fd = open("/etc/passwd", O_RDONLY);
    if (fd == -1)
    {
        Msg.serr("open");
        return;
    }

    std::string content;
    char buffer[4096];

    for (;;)
    {
        const ssize_t bytesRead = read(fd, buffer, sizeof(buffer));
        if (bytesRead == 0)
        {
            break;
        }
        if (bytesRead == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            Msg.serr("read");
            if (close(fd) == -1)
            {
                Msg.serr("close");
            }
            return;
        }
        content.append(buffer, static_cast<std::size_t>(bytesRead));
    }
    if (close(fd) == -1)
    {
        Msg.serr("close");
        return;
    }

    std::istringstream stream(content);
    std::string line;

    while (std::getline(stream, line))
    {
        std::istringstream entry(line);

        std::string username, password, uid, gid, gecos, home;

        std::getline(entry, username, ':');
        std::getline(entry, password, ':');
        std::getline(entry, uid, ':');
        std::getline(entry, gid, ':');
        std::getline(entry, gecos, ':');
        std::getline(entry, home, ':');

        if (std::stoul(uid) == currentUid)
        {
            // Found the relevant user.
            Msg.msg(username.c_str());
            Msg.msg(uid.c_str());
            Msg.msg(std::to_string(getgid()).c_str()); // get actual gid and not configured
            Msg.msg(home.c_str());
            break;
        }
    }
}

// ------- RedirectionCommand ------------

RedirectionCommand::RedirectionCommand(const char *cmd_line) : Command(cmd_line),
                                                               m_isDouble(false), m_command(""),
                                                               m_outputPath("")
{
    std::string commandLine(cmd_line);
    size_t position = commandLine.find('>');

    m_isDouble = commandLine[position + 1] == '>';
    size_t operatorLength = m_isDouble ? 2 : 1;

    m_command = _trim(commandLine.substr(0, position));
    if (!m_command.empty() && m_command.back() == '&')
    {
        m_command.pop_back();
        m_command = _rtrim(m_command);
    }
    m_outputPath = _trim(commandLine.substr(position + operatorLength));
}

void RedirectionCommand::execute()
{

    std::cout.flush();

    // Save the terminal's stdout.
    int savedStdout = dup(STDOUT_FILENO);
    if (savedStdout == -1)
    {
        Msg.serr("dup");
        return;
    }

    int flags = O_WRONLY | O_CREAT |
                (m_isDouble ? O_APPEND : O_TRUNC);

    int fileFd = open(m_outputPath.c_str(), flags, 0666);
    if (fileFd == -1)
    {
        Msg.serr("open");
        if (close(savedStdout) == -1)
        {
            Msg.serr("close");
        }
        return;
    }

    // point std::cout to fileFd
    if (dup2(fileFd, STDOUT_FILENO) == -1)
    {
        Msg.serr("dup2");
        if (close(fileFd) == -1)
        {
            Msg.serr("close");
        }
        if (close(savedStdout) == -1)
        {
            Msg.serr("close");
        }
        return;
    }

    if (close(fileFd) == -1)
    {
        Msg.serr("close");
    }
    else
    {
        SmallShell::getInstance().executeCommand(m_command.c_str());
    }

    // Send buffered output to the file before restoring stdout.
    std::cout.flush();

    int restoreResult;
    do
    {
        restoreResult = dup2(savedStdout, STDOUT_FILENO);
    } while (restoreResult == -1 && (errno == EINTR || errno == EBUSY));

    if (restoreResult == -1)
    {
        Msg.serr("dup2");
        return; // Keep the saved descriptor open if restoration failed.
    }

    if (close(savedStdout) == -1)
    {
        Msg.serr("close");
    }
}

// --------- PipeCommand ---------

PipeCommand::PipeCommand(const char *cmd_line) : Command(cmd_line), m_isAmpersand(false), m_lhsCommand(""), m_rhsCommand("")
{
    std::string commandLine(cmd_line);
    size_t position = commandLine.find('|');

    m_isAmpersand = commandLine[position + 1] == '&';
    size_t operatorLength = m_isAmpersand ? 2 : 1;

    m_lhsCommand = _trim(commandLine.substr(0, position));
    m_rhsCommand = _trim(commandLine.substr(position + operatorLength));
}

void PipeCommand::execute()
{
    if (m_lhsCommand == "" || m_rhsCommand == "")
    {
        return;
    }
    int pipeFd[2];
    if (pipe(pipeFd) == -1)
    {
        Msg.serr("pipe");
        return;
    }

    std::cout.flush();
    std::cerr.flush();

    pid_t leftPid = fork();
    if (leftPid == -1)
    {
        Msg.serr("fork");
        if (close(pipeFd[0]) == -1)
        {
            Msg.serr("close");
        }
        if (close(pipeFd[1]) == -1)
        {
            Msg.serr("close");
        }
        return;
    }

    if (leftPid == 0)
    {
        if (setpgrp() == -1)
        {
            Msg.serr("setpgrp");
            exit(1);
        }

        int outputFd = m_isAmpersand ? STDERR_FILENO : STDOUT_FILENO;
        if (dup2(pipeFd[1], outputFd) == -1)
        {
            Msg.serr("dup2");
            exit(1);
        }

        if (close(pipeFd[0]) == -1)
        {
            Msg.serr("close");
            exit(1);
        }
        if (close(pipeFd[1]) == -1)
        {
            Msg.serr("close");
            exit(1);
        }

        SmallShell::getInstance().executeCommand(m_lhsCommand.c_str(), true);

        std::cout.flush();
        std::cerr.flush();
        exit(0);
    }

    pid_t rightPid = fork();
    if (rightPid == -1)
    {
        Msg.serr("fork");
        if (close(pipeFd[0]) == -1)
        {
            Msg.serr("close");
        }
        if (close(pipeFd[1]) == -1)
        {
            Msg.serr("close");
        }

        // Stop the first child because its reader couldn't be started.
        if (kill(leftPid, SIGKILL) == -1)
        {
            Msg.serr("kill");
        }

        while (waitpid(leftPid, nullptr, 0) == -1)
        {
            if (errno != EINTR)
            {
                Msg.serr("waitpid");
                break;
            }
        }
        return;
    }

    if (rightPid == 0)
    {
        if (setpgrp() == -1)
        {
            Msg.serr("setpgrp");
            exit(1);
        }

        // Child 2 reads stdin from the pipe.
        if (dup2(pipeFd[0], STDIN_FILENO) == -1)
        {
            Msg.serr("dup2");
            exit(1);
        }

        if (close(pipeFd[0]) == -1)
        {
            Msg.serr("close");
            exit(1);
        }
        if (close(pipeFd[1]) == -1)
        {
            Msg.serr("close");
            exit(1);
        }

        SmallShell::getInstance().executeCommand(m_rhsCommand.c_str(), true);

        std::cout.flush();
        std::cerr.flush();
        exit(0);
    }

    // Parent: neither reads nor writes through the pipe.
    if (close(pipeFd[0]) == -1)
    {
        Msg.serr("close");
    }
    if (close(pipeFd[1]) == -1)
    {
        Msg.serr("close");
    }

    while (waitpid(leftPid, nullptr, 0) == -1)
    {
        if (errno != EINTR)
        {
            Msg.serr("waitpid");
            break;
        }
    }

    while (waitpid(rightPid, nullptr, 0) == -1)
    {
        if (errno != EINTR)
        {
            Msg.serr("waitpid");
            break;
        }
    }
}

// Bonus additions:

// --------- timeout Command ---------
std::vector<TimeoutCommand::TimedEntry> TimeoutCommand::alarmsVector;

TimeoutCommand::TimeoutCommand(const char *cmd_line, std::string parsedLine, bool isBackground) : Command(cmd_line)
{
    m_isBackground = isBackground;
    m_isValid = false;
    m_duration = 0;

    char *args[COMMAND_MAX_ARGS + 2] = {nullptr};
    int argc = _parseCommandLine(parsedLine.c_str(), args);

    if (argc < 3)
    {
        for (int i = 0; i < argc; ++i)
        {
            std::free(args[i]);
        }
        Msg.rerr("timeout: invalid arguments");
        return;
    }

    if (!isOnlyDigits(args[1]))
    {
        for (int i = 0; i < argc; ++i)
        {
            std::free(args[i]);
        }
        Msg.rerr("timeout: invalid arguments");
        return;
    }

    int dur = std::atoi(args[1]);
    if (dur <= 0)
    {
        for (int i = 0; i < argc; ++i)
        {
            std::free(args[i]);
        }
        Msg.rerr("timeout: invalid arguments");
        return;
    }

    std::string inner;
    for (int i = 2; i < argc; ++i)
    {
        if (i > 2)
        {
            inner += " ";
        }
        inner += args[i];
    }

    for (int i = 0; i < argc; ++i)
    {
        std::free(args[i]);
    }

    m_duration = dur;
    m_isValid = true;
    m_innerCommand = inner;
}

void TimeoutCommand::addTimedCommand(const pid_t pid, const std::string &commandLine, const int duration)
{
    sigset_t alarmSet, oldSet;
    sigemptyset(&alarmSet);
    sigaddset(&alarmSet, SIGALRM);
    sigprocmask(SIG_BLOCK, &alarmSet, &oldSet);
    alarmsVector.push_back({pid, commandLine, time(nullptr), duration, false});
    goOverAllAlarms();
    sigprocmask(SIG_SETMASK, &oldSet, nullptr);
}

void TimeoutCommand::removeTimedCommand(const pid_t pid)
{
    sigset_t alarmSet, oldSet;
    sigemptyset(&alarmSet);
    sigaddset(&alarmSet, SIGALRM);
    sigprocmask(SIG_BLOCK, &alarmSet, &oldSet);

    for (auto entry = alarmsVector.begin(); entry != alarmsVector.end();)
    {
        if (entry->pid == pid)
        {
            entry = alarmsVector.erase(entry);
        }
        else
        {
            ++entry;
        }
    }
    goOverAllAlarms();
    sigprocmask(SIG_SETMASK, &oldSet, nullptr);
}

void TimeoutCommand::handleAlarm()
{
    time_t now = time(nullptr);
    for (TimedEntry &entry : alarmsVector)
    {
        if (!entry.expiredAlarm)
        {
            if (entry.startTime + entry.duration <= now)
            {
                kill(entry.pid, SIGKILL);
                write(STDOUT_FILENO, "smash: ", sizeof("smash: ") - 1);
                write(STDOUT_FILENO, entry.originalCommandLine.c_str(), entry.originalCommandLine.size());
                write(STDOUT_FILENO, " timed out!\n", sizeof(" timed out!\n") - 1);
                entry.expiredAlarm = true;
            }
        }
    }
    TimeoutCommand::goOverAllAlarms();
}

void TimeoutCommand::goOverAllAlarms()
{
    time_t now = time(nullptr);
    time_t soonest = -1;
    for (TimedEntry &entry : alarmsVector)
    {
        if (!entry.expiredAlarm)
        {
            time_t remaining = entry.startTime + entry.duration - now;
            if (remaining < 1)
            {
                remaining = 1;
            }
            if (soonest == -1 || remaining < soonest)
            {
                soonest = remaining;
            }
        }
    }
    if (soonest == -1)
    {
        alarm(0);
    }
    else
    {
        alarm(soonest);
    }
}
void TimeoutCommand::execute()
{
    if (!m_isValid)
    {
        return;
    }

    std::string firstWord = m_innerCommand.substr(0, m_innerCommand.find_first_of(WHITESPACE));
    if (RESERVED_KEYWORDS.count(firstWord) != 0)
    {
        SmallShell::getInstance().executeCommand(m_innerCommand.c_str());
        return;
    }

    std::cout.flush();
    std::cerr.flush();

    pid_t pid = fork();
    if (pid == 0)
    {
        if (setpgrp() == -1)
        {
            Msg.serr("setpgrp");
            exit(1);
        }

        SmallShell::getInstance().executeCommand(m_innerCommand.c_str(), true);
        std::cout.flush();
        std::cerr.flush();
        exit(0);
    }
    else if (pid == -1)
    {
        Msg.serr("fork");
        return;
    }
    else
    {
        addTimedCommand(pid, getCmdLine(), m_duration);

        if (m_isBackground)
        {
            SmallShell::getInstance().addJob(getCmdLine(), pid);
            return;
        }

        SmallShell::getInstance().setFgPid(pid);
        pid_t result;
        do
        {
            result = waitpid(pid, nullptr, 0);
        } while (result == -1 && errno == EINTR);
        SmallShell::getInstance().setFgPid(-1);

        if (result == -1)
        {
            Msg.serr("waitpid");
        }
        removeTimedCommand(pid);
    }
}
