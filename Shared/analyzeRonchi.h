#ifndef ANALYZE_RONCHI
#define ANALYZE_RONCHI
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

  typedef void (*PrintFunc)(const char *, va_list);
  int analyzeLaserRonchigram(void *array, int dtype, int nx, int ny, float pixelSize,
                             int reduction1, int padSize, int filtType, int reduction2,
                             float kernelSigma, float *red1Array, int debug,
                             float xfreqs[2], float yfreqs[2], float phases[2],
                             void (*twoDfft)(float *, int, int, int));
  void setRonchiPrintFunc(PrintFunc func);

#ifdef __cplusplus
}
#endif

#endif
