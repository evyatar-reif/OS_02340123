// Ver: 20-10-2026
#ifndef SMASH_COMMAND_H_
#define SMASH_COMMAND_H_

#include <vector>
#include <string>
#include <iosfwd>
#include <utility>
#include <sys/types.h>
//Bonus additons:
#include <ctime>
//Bonus additions end
#define COMMAND_MAX_LENGTH (200)
#define COMMAND_MAX_ARGS (20)


class MessageReporter
{
public:
    void serr(const char *operation) const;
    void rerr(const char *message) const;
    void smsg(const char *message) const;
    void msg(const char *message) const;
};

extern const MessageReporter Msg;

class Command
{
protected:
    std::string m_cmdLine;

public:
    Command(const char *cmd_line);

    virtual ~Command() = default;

    const std::string &getCmdLine() const;

    virtual void execute() = 0;

    // virtual void prepare();
    // virtual void cleanup();
};

class BuiltInCommand : public Command
{
public:
    BuiltInCommand(const char *cmd_line);

    virtual ~BuiltInCommand()
    {
    }
};

class ChPromptCommand : public BuiltInCommand
{
private:
    std::string m_newPrompt;

public:
    ChPromptCommand(const char *cmd_line);
    void execute() override;
};

class PwdCommand : public BuiltInCommand
{
public:
    PwdCommand(const char *cmd_line);
    void execute() override;
};

class ExternalCommand : public Command
{
private:
    char *m_args[COMMAND_MAX_ARGS + 2];
    bool m_isBackground;
    std::string m_bashCommand;

public:
    ExternalCommand(const char *cmd_line, const char *exec_line, bool isBackground);

    virtual ~ExternalCommand()
    {
    }

    void execute() override;
    void executeInCurrentProcess();

    bool checkIsComplexCommand(const char *cmd_line) const;
};

class RedirectionCommand : public Command
{
    // TODO: Add your data members
    bool m_isDouble;
    std::string m_command;
    std::string m_outputPath;

public:
    explicit RedirectionCommand(const char *cmd_line);

    virtual ~RedirectionCommand()
    {
    }

    void execute() override;
};

class PipeCommand : public Command
{
    // TODO: Add your data members
private:
    bool m_isAmpersand;
    std::string m_lhsCommand;
    std::string m_rhsCommand;

public:
    PipeCommand(const char *cmd_line);

    virtual ~PipeCommand()
    {
    }

    void execute() override;
};

class DiskUsageCommand : public Command
{
private:
    std::string m_path;

public:
    DiskUsageCommand(const char *cmd_line);

    virtual ~DiskUsageCommand()
    {
    }

    void execute() override;
};

class WhoAmICommand : public Command
{
public:
    WhoAmICommand(const char *cmd_line);

    virtual ~WhoAmICommand()
    {
    }

    void execute() override;
};

//Bonus additions:
class TimeoutCommand : public Command
{
private:
    // TODO: Add your data members **BONUS: 10 Points**
    int m_duration;
    std::string m_innerCommand;
    bool m_isBackground;
    bool m_isValid;

    struct TimedEntry
    {
        pid_t pid;
        std::string originalCommandLine;
        time_t startTime;
        int duration;
        bool expiredAlarm;
    };
    static std::vector<TimedEntry> alarmsVector;
    static void goOverAllAlarms();

    
public:
    TimeoutCommand(const char *cmd_line, std::string parsedLine, bool isBackground);

    virtual ~TimeoutCommand()
    {
    }

    void execute() override;
    static void addTimedCommand(const pid_t pid, const std::string &commandLine, const int duration);
    static void removeTimedCommand(const pid_t pid);
    static void handleAlarm();
};


//end bonus additions

class ChangeDirCommand : public BuiltInCommand
{
    enum ChangeDirType
    {
        PATH,
        DASH,
        DOTDOT,
        NOOP
    };
    // TODO: Add your data members
private:
    ChangeDirType m_type;
    std::string m_path;

public:
    ChangeDirCommand(const char *cmd_line, const std::string &lastPwd);

    virtual ~ChangeDirCommand()
    {
    }

    void execute() override;
};

class GetCurrDirCommand : public BuiltInCommand
{
public:
    GetCurrDirCommand(const char *cmd_line);

    virtual ~GetCurrDirCommand()
    {
    }

    void execute() override;
};

class ShowPidCommand : public BuiltInCommand
{
public:
    ShowPidCommand(const char *cmd_line);

    virtual ~ShowPidCommand()
    {
    }

    void execute() override;
};

class JobsList;

class QuitCommand : public BuiltInCommand
{
private:
    bool m_isKill;
    JobsList *m_jobs;

public:
    QuitCommand(const char *cmd_line, JobsList *jobs);

    virtual ~QuitCommand()
    {
    }

    void execute() override;
};

class JobsList
{
public:
    class JobEntry
    {
    private:
        int m_jid;
        pid_t m_pid;
        std::string m_cmdLine;
        bool m_isStopped;

        friend std::ostream &operator<<(std::ostream &out, const JobEntry &job);

    public:
        JobEntry(int jid, pid_t pid, const std::string &cmdLine, bool isStopped);

        int getJobId() const;
        pid_t getPid() const;
        const std::string &getCmdLine() const;
        bool isStopped() const;
        void setStopped(bool isStopped);
    };

    JobsList();

    ~JobsList();

    void addJob(const std::string &cmdLine, pid_t pid, bool isStopped = false);

    void printJobsList();

    void killAllJobs();

    void removeFinishedJobs();

    JobEntry *getJobById(const int jobId);

    void removeJobById(int jobId);

    JobEntry *getMaxJob();

    JobEntry *getLastStoppedJob(int *jobId);

    // TODO: Add extra methods or modify exisitng ones as needed
    void updateCurrentJobId();

    int getSize() const;

private:
    pid_t m_ownerPid;
    int m_currentJid;
    std::vector<JobEntry> m_jobs;
};

class JobsCommand : public BuiltInCommand
{
private:
    JobsList *m_jobs;

public:
    JobsCommand(const char *cmd_line, JobsList *jobs);

    virtual ~JobsCommand()
    {
    }

    void execute() override;
};

class KillCommand : public BuiltInCommand
{
private:
    int m_jid;
    JobsList::JobEntry *m_foundJob;
    JobsList *m_jobs;
    int m_signal;

public:
    KillCommand(const char *cmd_line, JobsList *jobs);

    virtual ~KillCommand()
    {
    }

    void execute() override;
};

class ForegroundCommand : public BuiltInCommand
{
private:
    int m_jid;
    JobsList::JobEntry *m_foundJob;
    JobsList *m_jobs;

public:
    ForegroundCommand(const char *cmd_line, JobsList *jobs);

    virtual ~ForegroundCommand()
    {
    }

    void execute() override;
};

class AliasCommand : public BuiltInCommand
{
private:
    std::string m_alias;
    std::string m_command;
    bool m_isBlank;

public:
    AliasCommand(const char *cmd_line);

    virtual ~AliasCommand()
    {
    }

    void execute() override;
};

class UnAliasCommand : public BuiltInCommand
{
private:
    std::vector<std::string> m_aliases;

public:
    UnAliasCommand(const char *cmd_line);

    virtual ~UnAliasCommand()
    {
    }

    void execute() override;
};

class UnSetEnvCommand : public BuiltInCommand
{
private:
    std::vector<std::string> m_variables;

public:
    UnSetEnvCommand(const char *cmd_line);

    virtual ~UnSetEnvCommand()
    {
    }

    void execute() override;
};

class GetFileTypeCommand : public BuiltInCommand
{
private:
    std::string m_fileName;

public:
    GetFileTypeCommand(const char *cmd_line);

    virtual ~GetFileTypeCommand()
    {
    }

    void execute() override;
};

class SmallShell
{
private:
    // TODO: Add your data members
    std::string m_prompt;
    std::string m_lastPwd;
    JobsList m_jobsList;
    std::vector<std::pair<std::string, std::string>> m_aliases;
    pid_t m_fgPid;
    SmallShell();    


public:
    Command *CreateCommand(const char *cmd_line);

    SmallShell(SmallShell const &) = delete;     // disable copy ctor
    void operator=(SmallShell const &) = delete; // disable = operator
    static SmallShell &getInstance()             // make SmallShell singleton
    {
        static SmallShell instance; // Guaranteed to be destroyed.
        // Instantiated on first use.
        return instance;
    }

    ~SmallShell();

    void executeCommand(const char *cmd_line, bool alreadyForked = false);
    void addJob(const std::string &cmdLine, pid_t pid, bool isStopped = false);
    void printAlias(const std::pair<std::string, std::string> &alias) const;
    void printAllAliases() const;
    const std::pair<std::string, std::string> *findAlias(const std::string &name) const;
    bool addAlias(const std::string &name, const std::string &command);
    bool removeAlias(const std::string &name);

    // TODO: add extra methods as needed
    void setPrompt(const std::string &newPrompt);
    std::string getPrompt() const;

    void setLastPwd(const std::string &newLastPwd);
    std::string getLastPwd() const;

    void setFgPid(pid_t pid);
    pid_t getFgPid() const;

    std::string getCwd() const;

   
};

#endif // SMASH_COMMAND_H_
