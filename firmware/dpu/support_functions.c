#include "header.h"

uint64_t bit_set(uint64_t number, uint64_t n)
{
    return number | ((uint64_t)1 << n);
}

uint64_t bit_clear(uint64_t number, uint64_t n)
{
    return number & (~((uint64_t)0x1 << n));
}

uint64_t bit_set_to(uint64_t number, uint64_t n, uint64_t x)
{
    return (number & ~((uint64_t)1 << n)) | ((uint64_t)x << n);
}

uint8_t bit_check(uint64_t number, uint64_t n)
{
    return (number >> n) & (uint64_t)1;
}