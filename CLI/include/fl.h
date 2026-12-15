#ifndef FL_CLI_H
#define FL_CLI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FRAMELOCK_CLI_VERSION "0.1.0"

/* Documented process exit codes. A recorded HOLD is a successful inspection. */
enum {
    FL_EXIT_OK = 0,
    FL_EXIT_IO = 1,
    FL_EXIT_USAGE = 2,
    FL_EXIT_MISSING = 3,
    FL_EXIT_UNAVAILABLE = 4,
    FL_EXIT_EVIDENCE = 5
};

#endif
