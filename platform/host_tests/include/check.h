/* CHECK() names the line that failed and stops the test. Author: Mahad Faisal* (2026) */
#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>
#include <stdlib.h>
#define CHECK(what) \
    do { if(!(what)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #what); exit(1); } } while(0)
#endif
