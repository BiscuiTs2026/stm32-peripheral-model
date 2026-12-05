#include "test_host.h"

static int s_failures;
static int s_checks;

void pm_test_check(bool result, const char *file, int line, const char *expr)
{
    ++s_checks;
    if (!result) {
        printf("FAIL %s:%d  %s\n", file, line, expr);
        ++s_failures;
    }
}

int main(void)
{
    test_host_containers();
    test_host_uart();
    test_host_spi();
    test_host_i2c();
    test_host_adc();
    test_host_timers();
    test_host_actuators();
    test_host_time();

    printf("\n%d checks, %d failure(s)\n", s_checks, s_failures);
    return (s_failures == 0) ? 0 : 1;
}
