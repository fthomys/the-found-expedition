#ifndef FOUND_EXPEDITION_CRASH_H
#define FOUND_EXPEDITION_CRASH_H

/* Serves the trapped hardware registers (APU, USB) and reports every other
 * fault with the guest registers and the guest call chain. */
void crash_handler_install(void);

/* The part of the report that does not depend on the host system. */
void crash_print_guest_state(void);

#endif
