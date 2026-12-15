#include "fl.h"
#include "fl_json.h"
#include "fl_live.h"
#include "fl_recording.h"
#include "fl_render.h"
#include "fl_scenario.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    OPT_FILE = 1u << 0,
    OPT_EVENT = 1u << 1,
    OPT_CONFIG = 1u << 2,
    OPT_SNAPSHOT = 1u << 3
};

typedef struct {
    bool json;
    bool no_color;
    bool snapshot;
    bool has_event;
    size_t event;
    const char *file;
    const char *config;
} cli_args;

static int print_error(int exit_code, const char *category, const char *fmt, ...)
{
    fprintf(stderr, "framelock: %s: ", category);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    return exit_code;
}

static const char *category_for_exit(int code)
{
    switch (code) {
    case FL_EXIT_USAGE: return "invalid arguments";
    case FL_EXIT_MISSING: return "missing file";
    case FL_EXIT_UNAVAILABLE: return "service unavailable";
    case FL_EXIT_EVIDENCE: return "invalid evidence";
    default: return "I/O error";
    }
}

static void print_help(FILE *out)
{
    fputs(
        "Usage: framelock COMMAND [OPTIONS]\n"
        "\n"
        "FRAMELOCK-X command-line interface for recorded-evidence inspection,\n"
        "portable offline verification and read-only QNX diagnostics.\n"
        "\n"
        "Commands:\n"
        "  status              Read authoritative QNX safety status (read-only W_STATUS)\n"
        "  inspect             Inspect one recorded event, or read a native pose snapshot\n"
        "  replay              Summarize a FRAMELOCK-X JSONL recording or select an event\n"
        "  verify              Evaluate a portable .flx scenario offline (core/verifier.c)\n"
        "  report              Emit a machine-readable JSON report for a recording or run\n"
        "\n"
        "Common options:\n"
        "  --json              Emit valid machine-readable JSON\n"
        "  --no-color          Disable ANSI styling (automatic when stdout is not a TTY)\n"
        "  --help, -h          Show this help\n"
        "  --version           Show version\n"
        "\n"
        "Command options:\n"
        "  status              (none)\n"
        "  inspect             --file PATH --event N   |   --snapshot\n"
        "  replay              --file PATH [--event N]\n"
        "  verify              --file PATH [--config PATH]\n"
        "  report              --file PATH [--config PATH]\n"
        "\n"
        "  Event indexes are zero-based. Recording JSONL may contain workbench_frame\n"
        "  records (schemas 1 and 2, including {\"frame\": ...} wrappers), portable\n"
        "  replays, or raw QNX event logs. verify requires the .flx scenario format.\n"
        "  For verify/report on .flx files, --config defaults to the repository's\n"
        "  core/verifier.defaults.toml when it can be found from the working\n"
        "  directory or executable location.\n"
        "\n"
        "Exit codes:\n"
        "  0  Success (a recorded HOLD or AMBIGUOUS is a successful inspection)\n"
        "  1  I/O error\n"
        "  2  Invalid arguments\n"
        "  3  Missing recording, scenario or configuration file\n"
        "  4  QNX service unavailable\n"
        "  5  Invalid or malformed evidence, scenario or configuration\n",
        out);
}

static bool validate_event_index(const char *text, size_t *out)
{
    if (text == NULL || text[0] == '\0') return false;
    uint64_t value = 0;
    for (const char *p = text; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') return false;
        const unsigned digit = (unsigned)(*p - '0');
        if (value > (UINT64_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (value > (uint64_t)SIZE_MAX) return false;
    *out = (size_t)value;
    return true;
}

static bool parse_args(int argc, char **argv, cli_args *args, unsigned allowed,
                       int *exit_code)
{
    memset(args, 0, sizeof *args);
    for (int i = 2; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "--json") == 0) {
            args->json = true;
        } else if (strcmp(arg, "--no-color") == 0) {
            args->no_color = true;
        } else if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            print_help(stdout);
            *exit_code = FL_EXIT_OK;
            return false;
        } else if (strcmp(arg, "--snapshot") == 0) {
            if ((allowed & OPT_SNAPSHOT) == 0) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "--snapshot is not valid for this command");
                return false;
            }
            args->snapshot = true;
        } else if (strncmp(arg, "--file=", 7) == 0 || strcmp(arg, "--file") == 0) {
            if ((allowed & OPT_FILE) == 0) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "--file is not valid for this command");
                return false;
            }
            const char *value = arg[6] == '=' ? arg + 7 : NULL;
            if (value == NULL) {
                if (i + 1 >= argc) {
                    *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                             "--file requires a path");
                    return false;
                }
                value = argv[++i];
            }
            if (args->file != NULL) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "--file supplied more than once");
                return false;
            }
            args->file = value;
        } else if (strncmp(arg, "--event=", 8) == 0 || strcmp(arg, "--event") == 0) {
            if ((allowed & OPT_EVENT) == 0) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "--event is not valid for this command");
                return false;
            }
            const char *value = arg[7] == '=' ? arg + 8 : NULL;
            if (value == NULL) {
                if (i + 1 >= argc) {
                    *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                             "--event requires an index");
                    return false;
                }
                value = argv[++i];
            }
            if (args->has_event) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "--event supplied more than once");
                return false;
            }
            if (!validate_event_index(value, &args->event)) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "invalid event index '%s' (expected a non-negative integer)",
                                         value);
                return false;
            }
            args->has_event = true;
        } else if (strncmp(arg, "--config=", 9) == 0 || strcmp(arg, "--config") == 0) {
            if ((allowed & OPT_CONFIG) == 0) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "--config is not valid for this command");
                return false;
            }
            const char *value = arg[8] == '=' ? arg + 9 : NULL;
            if (value == NULL) {
                if (i + 1 >= argc) {
                    *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                             "--config requires a path");
                    return false;
                }
                value = argv[++i];
            }
            if (args->config != NULL) {
                *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                         "--config supplied more than once");
                return false;
            }
            args->config = value;
        } else if (arg[0] == '-') {
            *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                     "unknown option '%s'", arg);
            return false;
        } else {
            *exit_code = print_error(FL_EXIT_USAGE, "invalid arguments",
                                     "unexpected argument '%s'", arg);
            return false;
        }
    }
    return true;
}

static bool resolve_default_config(const char *argv0, char *out, size_t size)
{
    const char *candidates[] = {
        "../core/verifier.defaults.toml",
        "core/verifier.defaults.toml",
        "../../core/verifier.defaults.toml"
    };
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0]; ++i) {
        FILE *probe = fopen(candidates[i], "rb");
        if (probe != NULL) {
            fclose(probe);
            if (strlen(candidates[i]) < size) {
                memcpy(out, candidates[i], strlen(candidates[i]) + 1);
                return true;
            }
        }
    }
    if (argv0 != NULL) {
        const char *slash = NULL;
        for (const char *p = argv0; *p != '\0'; ++p) {
            if (*p == '/' || *p == '\\') slash = p;
        }
        if (slash != NULL) {
            const size_t dir_len = (size_t)(slash - argv0) + 1;
            const char *tails[] = {
                "../../../core/verifier.defaults.toml",
                "../../core/verifier.defaults.toml",
                "../core/verifier.defaults.toml"
            };
            for (size_t i = 0; i < sizeof tails / sizeof tails[0]; ++i) {
                const size_t total = dir_len + strlen(tails[i]) + 1;
                if (total > size) continue;
                memcpy(out, argv0, dir_len);
                memcpy(out + dir_len, tails[i], strlen(tails[i]) + 1);
                FILE *probe = fopen(out, "rb");
                if (probe != NULL) {
                    fclose(probe);
                    return true;
                }
            }
        }
    }
    return false;
}

static int command_status(int argc, char **argv)
{
    cli_args args;
    int exit_code = FL_EXIT_USAGE;
    if (!parse_args(argc, argv, &args, 0, &exit_code)) return exit_code;
    fl_ui ui;
    fl_ui_init(&ui, args.no_color, args.json);
    fl_live_reply reply;
    const int code = fl_live_status(&reply);
    if (args.json) fl_live_emit_status_json(stdout, &reply, true);
    else fl_live_print_status(stdout, &ui, &reply);
    return fflush(stdout) == 0 ? code : FL_EXIT_IO;
}

static int command_inspect(int argc, char **argv)
{
    cli_args args;
    int exit_code = FL_EXIT_USAGE;
    if (!parse_args(argc, argv, &args, OPT_FILE | OPT_EVENT | OPT_SNAPSHOT, &exit_code)) {
        return exit_code;
    }
    fl_ui ui;
    fl_ui_init(&ui, args.no_color, args.json);
    if (args.snapshot) {
        if (args.file != NULL || args.has_event) {
            return print_error(FL_EXIT_USAGE, "invalid arguments",
                               "--snapshot cannot be combined with --file or --event");
        }
        fl_live_reply reply;
        const int code = fl_live_snapshot(&reply);
        if (args.json) fl_live_emit_snapshot_json(stdout, &reply, true);
        else fl_live_print_snapshot(stdout, &ui, &reply);
        return fflush(stdout) == 0 ? code : FL_EXIT_IO;
    }
    if (args.file == NULL) {
        return print_error(FL_EXIT_USAGE, "invalid arguments",
                           "inspect requires --file PATH --event N or --snapshot");
    }
    if (!args.has_event) {
        return print_error(FL_EXIT_USAGE, "invalid arguments",
                           "inspect --file requires --event N (zero-based)");
    }
    fl_recording rec;
    char error[512];
    const int code = fl_recording_load(args.file, &rec, error, sizeof error);
    if (code != FL_EXIT_OK) return print_error(code, category_for_exit(code), "%s", error);
    if (args.event >= rec.count) {
        const size_t count = rec.count;
        const size_t last = count == 0 ? 0 : count - 1;
        fl_recording_free(&rec);
        return print_error(FL_EXIT_USAGE, "invalid arguments",
                           "event index %zu is out of range (recording has %zu events, 0..%zu)",
                           args.event, count, last);
    }
    int result = FL_EXIT_OK;
    if (args.json) {
        fl_emit_inspect_json(stdout, &rec, args.file, args.event, "inspect", true);
    } else if (rec.format == FL_RECORDING_WORKBENCH) {
        fl_print_workbench_detail(stdout, &ui, &rec, args.event);
    } else if (rec.format == FL_RECORDING_REPLAY) {
        fl_print_replay_detail(stdout, &ui, &rec, args.event);
    } else {
        fl_print_qnx_detail(stdout, &ui, &rec, args.event);
    }
    fl_recording_free(&rec);
    if (fflush(stdout) != 0 || ferror(stdout)) result = FL_EXIT_IO;
    return result;
}

static int command_replay(int argc, char **argv)
{
    cli_args args;
    int exit_code = FL_EXIT_USAGE;
    if (!parse_args(argc, argv, &args, OPT_FILE | OPT_EVENT, &exit_code)) return exit_code;
    if (args.file == NULL) {
        return print_error(FL_EXIT_USAGE, "invalid arguments", "replay requires --file PATH");
    }
    fl_recording rec;
    char error[512];
    const int code = fl_recording_load(args.file, &rec, error, sizeof error);
    if (code != FL_EXIT_OK) return print_error(code, category_for_exit(code), "%s", error);
    if (args.has_event && args.event >= rec.count) {
        const size_t count = rec.count;
        const size_t last = count == 0 ? 0 : count - 1;
        fl_recording_free(&rec);
        return print_error(FL_EXIT_USAGE, "invalid arguments",
                           "event index %zu is out of range (recording has %zu events, 0..%zu)",
                           args.event, count, last);
    }
    fl_ui ui;
    fl_ui_init(&ui, args.no_color, args.json);
    int result = FL_EXIT_OK;
    if (args.json) {
        if (args.has_event) {
            fl_emit_inspect_json(stdout, &rec, args.file, args.event, "replay", true);
        } else {
            fl_emit_recording_json(stdout, &rec, args.file, "framelock-cli-replay/1",
                                   "replay", true, true);
        }
    } else if (args.has_event) {
        if (rec.format == FL_RECORDING_WORKBENCH) {
            fl_print_workbench_detail(stdout, &ui, &rec, args.event);
        } else if (rec.format == FL_RECORDING_REPLAY) {
            fl_print_replay_detail(stdout, &ui, &rec, args.event);
        } else {
            fl_print_qnx_detail(stdout, &ui, &rec, args.event);
        }
    } else {
        fl_print_recording_summary(stdout, &ui, &rec, args.file);
    }
    fl_recording_free(&rec);
    if (fflush(stdout) != 0 || ferror(stdout)) result = FL_EXIT_IO;
    return result;
}

static int command_verify(int argc, char **argv)
{
    cli_args args;
    int exit_code = FL_EXIT_USAGE;
    if (!parse_args(argc, argv, &args, OPT_FILE | OPT_CONFIG, &exit_code)) return exit_code;
    if (args.file == NULL) {
        return print_error(FL_EXIT_USAGE, "invalid arguments", "verify requires --file PATH");
    }
    bool looks_json = false;
    const int probe = fl_file_looks_like_json(args.file, &looks_json);
    if (probe != FL_EXIT_OK) {
        return print_error(probe, category_for_exit(probe), "cannot open scenario '%s'", args.file);
    }
    if (looks_json) {
        return print_error(FL_EXIT_EVIDENCE, "invalid evidence",
                           "verify accepts the portable .flx scenario format; JSON recordings "
                           "lack complete stateful verifier inputs (session, sequence, receipt). "
                           "Use inspect, replay or report for recordings");
    }
    char default_config[1024];
    const char *config_path = args.config;
    if (config_path == NULL) {
        if (!resolve_default_config(argv[0], default_config, sizeof default_config)) {
            return print_error(FL_EXIT_MISSING, "missing file",
                               "cannot locate core/verifier.defaults.toml; pass --config PATH");
        }
        config_path = default_config;
    }
    fl_scenario_result result;
    char error[512];
    const int code = fl_scenario_run(config_path, args.file, &result, error, sizeof error);
    if (code != FL_EXIT_OK) return print_error(code, category_for_exit(code), "%s", error);
    fl_ui ui;
    fl_ui_init(&ui, args.no_color, args.json);
    int run_result = FL_EXIT_OK;
    if (args.json) {
        fl_scenario_emit_report(stdout, &result, config_path, args.file,
                                "framelock-cli-verify/1", "verify", true);
    } else {
        fl_scenario_print(stdout, &ui, &result, config_path, args.file);
    }
    fl_scenario_free(&result);
    if (fflush(stdout) != 0 || ferror(stdout)) run_result = FL_EXIT_IO;
    return run_result;
}

static int command_report(int argc, char **argv)
{
    cli_args args;
    int exit_code = FL_EXIT_USAGE;
    if (!parse_args(argc, argv, &args, OPT_FILE | OPT_CONFIG, &exit_code)) return exit_code;
    if (args.file == NULL) {
        return print_error(FL_EXIT_USAGE, "invalid arguments", "report requires --file PATH");
    }
    bool looks_json = false;
    const int probe = fl_file_looks_like_json(args.file, &looks_json);
    if (probe != FL_EXIT_OK) {
        return print_error(probe, category_for_exit(probe), "cannot open file '%s'", args.file);
    }
    int result = FL_EXIT_OK;
    if (looks_json) {
        if (args.config != NULL) {
            return print_error(FL_EXIT_USAGE, "invalid arguments",
                               "--config applies only to .flx scenario reports");
        }
        fl_recording rec;
        char error[512];
        const int code = fl_recording_load(args.file, &rec, error, sizeof error);
        if (code != FL_EXIT_OK) return print_error(code, category_for_exit(code), "%s", error);
        fl_emit_recording_json(stdout, &rec, args.file, "framelock-cli-report/1", "report",
                               true, true);
        fl_recording_free(&rec);
    } else {
        char default_config[1024];
        const char *config_path = args.config;
        if (config_path == NULL) {
            if (!resolve_default_config(argv[0], default_config, sizeof default_config)) {
                return print_error(FL_EXIT_MISSING, "missing file",
                                   "cannot locate core/verifier.defaults.toml; pass --config PATH");
            }
            config_path = default_config;
        }
        fl_scenario_result run;
        char error[512];
        const int code = fl_scenario_run(config_path, args.file, &run, error, sizeof error);
        if (code != FL_EXIT_OK) return print_error(code, category_for_exit(code), "%s", error);
        fl_scenario_emit_report(stdout, &run, config_path, args.file,
                                "framelock-cli-report/1", "report", true);
        fl_scenario_free(&run);
    }
    if (fflush(stdout) != 0 || ferror(stdout)) result = FL_EXIT_IO;
    return result;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        print_help(stderr);
        return FL_EXIT_USAGE;
    }
    const char *command = argv[1];
    if (strcmp(command, "--help") == 0 || strcmp(command, "-h") == 0 ||
        strcmp(command, "help") == 0) {
        print_help(stdout);
        return FL_EXIT_OK;
    }
    if (strcmp(command, "--version") == 0 || strcmp(command, "-V") == 0) {
        printf("framelock %s\n", FRAMELOCK_CLI_VERSION);
        return FL_EXIT_OK;
    }
    if (strcmp(command, "status") == 0) return command_status(argc, argv);
    if (strcmp(command, "inspect") == 0) return command_inspect(argc, argv);
    if (strcmp(command, "replay") == 0) return command_replay(argc, argv);
    if (strcmp(command, "verify") == 0) return command_verify(argc, argv);
    if (strcmp(command, "report") == 0) return command_report(argc, argv);
    if (command[0] == '-') {
        return print_error(FL_EXIT_USAGE, "invalid arguments", "unknown option '%s'", command);
    }
    return print_error(FL_EXIT_USAGE, "invalid arguments", "unknown command '%s'", command);
}
