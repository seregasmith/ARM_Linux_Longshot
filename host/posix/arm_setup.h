/* A direct start of the ARM Linux game needs the same builder channel as Setup's Play button.
   The installed helper owns the save lock and starts this executable again with the channel. */
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The builder already keeps the game log and copies it to stderr. Keep this file for startup only. */
static int setup_launch_log(void) {
    mkdir("diagnostics", 0755);
    mkdir("diagnostics/logs", 0755);
    int fd = open("diagnostics/logs/launch.log", O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) {
        perror("longshot: cannot open diagnostics/logs/launch.log");
        return STDERR_FILENO;
    }
    dprintf(fd, "longshot: starting the local builder (pid %ld)\n", (long)getpid());
    return fd;
}

static int setup_direct_start(int argc, char **argv) {
    char *program = realpath("/proc/self/exe", NULL);
    if (!program) {
        perror("longshot: cannot locate executable");
        return 1;
    }
    char *base = strrchr(program, '/');
    *base = '\0';
    if (chdir(program) != 0) {
        perror("longshot: cannot enter game folder");
        free(program);
        return 1;
    }
    *base = '/';
    int log = setup_launch_log();
    char **args = calloc((size_t)argc + 4, sizeof(*args));
    if (!args) {
        dprintf(log, "longshot: startup arguments: %s\n", strerror(errno));
        free(program);
        return 1;
    }
    args[0] = "./data/longshot-builder";
    args[1] = "game";
    args[2] = "--setup";
    args[3] = program;
    for (int i = 1; i < argc; ++i) args[i + 3] = argv[i];
    execv(args[0], args);
    dprintf(log, "longshot: cannot start data/longshot-builder: %s\n", strerror(errno));
    free(args);
    free(program);
    return 1;
}
