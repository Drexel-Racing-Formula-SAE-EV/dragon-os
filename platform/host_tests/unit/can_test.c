/* can_test.c. Author: Mahad Faisal* (2026) */
#include <stdio.h>
extern const unsigned can_scenario_count;
int can_scenario(unsigned i);
int main(void)
{
    int bad = 0;
    for(unsigned i = 0u; i < can_scenario_count; i++)
    {
        const int line = can_scenario(i);
        if(line != 0) { printf("FAIL scenario %u: can_scenarios.c:%d\n", i, line); bad = 1; }
    }
    if(!bad) printf("PASS CAN driver on a PC: %u scenarios\n", can_scenario_count);
    return bad;
}
