#include <time.h>
/* Separate translation unit: emulate the broken firmware libc symbol. */
time_t time(time_t *out) {
    if (out)
        *out = 18281;
    return 18281;
}
