#ifndef FOUND_EXPEDITION_CRASH_H
#define FOUND_EXPEDITION_CRASH_H

/* Serves the trapped hardware registers (APU, USB) and reports every other
 * fault with the guest registers and the guest call chain. */
void crash_handler_install(void);

/* Who called, seen from here: the host's stack, whose names are guest addresses.
 * Windows only, elsewhere the guest state has to do. */
void crash_print_calls(void);

#endif
