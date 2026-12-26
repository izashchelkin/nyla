static pid_t
SpawnProcess(const char** Argv, bool Quiet)
{
    if (!Argv[0][0])
        return -1;

    sigset_t Mask;
    sigemptyset(&Mask);
    sigset_t Default;
    sigemptyset(&Default);
    sigaddset(&Default, SIGPIPE);

    posix_spawnattr_t Attributes;
    posix_spawnattr_init(&Attributes);
    posix_spawnattr_setflags(&Attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSID |
                                              POSIX_SPAWN_CLOEXEC_DEFAULT);
    posix_spawnattr_setsigmask(&Attributes, &Mask);
    posix_spawnattr_setsigdefault(&Attributes, &Default);

    posix_spawn_file_actions_t Files;
    posix_spawn_file_actions_init(&Files);
    posix_spawn_file_actions_addopen(&Files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    if (Quiet) {
        posix_spawn_file_actions_addopen(&Files, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_adddup2(&Files, STDOUT_FILENO, STDERR_FILENO);
    } else {
        posix_spawn_file_actions_addinherit_np(&Files, STDOUT_FILENO);
        posix_spawn_file_actions_addinherit_np(&Files, STDERR_FILENO);
    }

    pid_t Pid = -1;
    int Error = posix_spawnp(&Pid, Argv[0], &Files, &Attributes, (char* const*)Argv, *_NSGetEnviron());
    posix_spawn_file_actions_destroy(&Files);
    posix_spawnattr_destroy(&Attributes);
    if (Error) {
        LOG("cannot start %s: %s", Argv[0], strerror(Error));
        return -1;
    }

    return Pid;
}
