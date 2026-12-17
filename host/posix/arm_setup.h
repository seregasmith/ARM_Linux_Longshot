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

/* Setup holds the install lock. Only this headless query uses a private, disposable cache. */
__attribute__((used, retain)) static const char setup_check_capability[] = "longshot-dump-check-v1";
static inline int setup_shader_check(int argc, char **argv) {
    unsetenv("LONGSHOT_DUMP_CHECK");
    if (argc != 4 || strcmp(argv[1], "--prepare-shaders") || strcmp(argv[2], "--check-shader-dump")) return 0;
    if (strcmp(argv[3], "on") && strcmp(argv[3], "off") && strcmp(argv[3], "auto")) return -1;
    const char *cache = getenv("LONGSHOT_SHADER_CACHE");
    if (!cache || *cache != '/' || setenv("LONGSHOT_DUMP_CHECK", argv[3], 1)) return -1;
    return 1;
}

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

/* Setup writes a single absolute ICD path. Never interpret the selection as a shell command. */
static void setup_steam_environment(int log) {
    unsetenv("HOS_FILE_LOG");
    const char *armada = "/usr/share/armada/turnip/devel/icd.aarch64.json";
    char driver[4096];
    FILE *f = fopen("config/steam-driver", "r");
    if (!f) return;
    const size_t n = fread(driver, 1, sizeof driver, f);
    const int ok = !ferror(f) && n > 6 && n < sizeof driver && driver[0] == '/' && driver[n - 1] == '\n';
    fclose(f);
    if (!ok) return;
    driver[n - 1] = 0;
    if (strcspn(driver, ":\r\n") != n - 1 || strcmp(driver + n - 6, ".json") || access(driver, R_OK)) {
        dprintf(log, "longshot: invalid or unavailable driver in config/steam-driver\n");
        return;
    }
    if (!strcmp(driver, armada)) setenv("DISPLAY", ":1", 1);
    if (!getenv("SteamAppId") && !getenv("SteamGameId") &&
        (getenv("VK_DRIVER_FILES") || getenv("VK_ICD_FILENAMES"))) return;
    setenv("VK_DRIVER_FILES", driver, 1);
    setenv("VK_ICD_FILENAMES", driver, 1);
    unsetenv("VK_LOADER_DRIVERS_SELECT");
    unsetenv("VK_LOADER_DRIVERS_DISABLE");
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
    setup_steam_environment(log);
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
