#ifndef LIBRARY_SETJMP_H
#define LIBRARY_SETJMP_H

/* The program owns the buffers, so their size does not matter here. */
typedef void *jmp_buf[1];
int library_setjmp(void *buffer) __attribute__((returns_twice));
#define setjmp(buffer) library_setjmp(buffer)

#endif
