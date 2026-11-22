#if !defined(__QNXNTO__) || !defined(__x86_64__)
#error "FRAMELOCK-X smoke test requires QNX Neutrino x86-64"
#endif

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    if (puts("FRAMELOCK-X: QNX Neutrino x86-64 smoke test") == EOF ||
        fflush(stdout) == EOF) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
