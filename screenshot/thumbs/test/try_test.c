#define main other_main
#include "pm4_test.c"
#undef main
int main(int argc, char **argv) { if (argc > 1) hd2gl_try = (uint32_t) atoi(argv[1]); return other_main(1, argv); }
