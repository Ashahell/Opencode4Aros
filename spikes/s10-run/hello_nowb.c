/* hello_nowb.c - plain C program with the Workbench startup path disabled (__nowbsupport). */
#include <stdio.h>
int __nowbsupport = 1;
int main(void) { FILE *f = fopen("RAM:hello_nowb.out", "a"); if (f) { fputs("hello_nowb main reached\n", f); fclose(f); } return 0; }
