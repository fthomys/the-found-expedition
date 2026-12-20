/* What the translated code uses of math.h; library.c passes the calls to the program. */
#ifndef LIBRARY_MATH_H
#define LIBRARY_MATH_H

#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define fabs(x) __builtin_fabs(x)
#define sqrt(x) __builtin_sqrt(x)
#define sqrtf(x) __builtin_sqrtf(x)
#define copysign(x, y) __builtin_copysign(x, y)
#define copysignf(x, y) __builtin_copysignf(x, y)

/* Only the code for ARM asks for these, in place of an instruction x86 has. */
enum { FP_NAN, FP_INFINITE, FP_ZERO, FP_SUBNORMAL, FP_NORMAL };
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)

double sin(double), cos(double), tan(double), atan2(double, double);
double log2(double), log1p(double), exp2(double), expm1(double);
double floor(double), ceil(double), trunc(double), rint(double), nearbyint(double);
double fmod(double, double), remquo(double, double, int *);
double frexp(double, int *), ldexp(double, int), scalbn(double, int);

#endif
