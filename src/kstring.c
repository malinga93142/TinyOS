/* kstring.c */
#include "../include/kstring.h"

#include <stdint.h>
void* kmemcpy(void* dst, const void* src, size_t n) {
  uint8_t* d = (uint8_t*)dst;
  const uint8_t* s = (const uint8_t*)src;
  for (size_t i = 0; i < n; i++) d[i] = s[i];
  return dst;
}

void* kmemset(void* dst, int val, size_t n) {
  uint8_t* d = (uint8_t*)dst;
  for (size_t i = 0; i < n; i++) d[i] = (uint8_t)val;
  return dst;
}

int kmemcmp(const void* a, const void* b, size_t n) {
  const uint8_t *pa = (const uint8_t*)a, *pb = (const uint8_t*)b;
  for (size_t i = 0; i < n; i++)
    if (pa[i] != pb[i]) return pa[i] - pb[i];
  return 0;
}
int kstrcmp(const char *a, const char *b) {
	while (*a && *a == *b) { a++; b++; }
	return (unsigned char)*a - (unsigned char)*b;
}