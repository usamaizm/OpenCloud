#include <stdio.h>
#include <string.h>

#include "opencloud/platform.h"
#include "opencloud/version.h"

static void print_usage(const char *program)
{
    (void)printf("OpenCloud %s\n", opencloud_version());
    (void)printf("Usage: %s [--help] [--version] [status]\n", program);
    (void)printf("\n");
    (void)printf("Commands:\n");
    (void)printf("  status      Show local build and platform information\n");
    (void)printf("\n");
    (void)printf("Options:\n");
    (void)printf("  --help      Show this help message\n");
    (void)printf("  --version   Show version information\n");
}

static int print_status(void)
{
    const opencloud_platform_info platform = opencloud_get_platform_info();

    (void)printf("OpenCloud local node (foundation build)\n");
    (void)printf("Version:      %s\n", opencloud_version());
    (void)printf("OS:           %s\n", platform.operating_system);
    (void)printf("Architecture: %s\n", platform.architecture);
    (void)printf("Compiler:     %s\n", platform.compiler);
    (void)printf("State:        initialized (no workload services yet)\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        print_usage(argv[0]);
        return 0;
    }

    if (argc == 2 && (strcmp(argv[1], "--help") == 0 ||
                      strcmp(argv[1], "-h") == 0)) {
        print_usage(argv[0]);
        return 0;
    }

    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        (void)printf("OpenCloud %s\n", opencloud_version());
        return 0;
    }

    if (argc == 2 && strcmp(argv[1], "status") == 0) {
        return print_status();
    }

    (void)fprintf(stderr, "Unknown command or arguments. Use --help.\n");
    return 2;
}
