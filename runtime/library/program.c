/* Stands for the program when a library is linked for macOS: only from a program it has
 * before it does the linker in our packages take a thread-local variable. Never runs. */
__thread char g_recomp_regs[1];

int main(void) { return 0; }
