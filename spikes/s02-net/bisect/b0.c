#include <stdio.h>
int main(int argc, char **argv) { FILE *f = fopen("RAM:b.trace", "a"); if (f) { fprintf(f, "b0 main argc=%d\n", argc); fclose(f); } printf("b0 ok\n"); return 0; }
