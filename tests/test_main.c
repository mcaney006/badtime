#include <stdio.h>

int test_scheduler_main(void);
int test_analyze_main(void);

int main(void)
{
        int fs = test_scheduler_main();
        int fa = test_analyze_main();
        if (fs + fa == 0) {
                printf("ALL TESTS PASSED\n");
                return 0;
        }
        fprintf(stderr, "%d failure(s)\n", fs + fa);
        return 1;
}
