#ifndef PRINT_H
#define PRINT_H

#ifndef NO_DEBUG_PRINT
    #include "stdio.h"
    #define log(...) printf(__VA_ARGS__)
#else
    #define log(...) ((void)sizeof(printf(__VA_ARGS__)))
#endif


#endif // PRINT_H
