/* hello_wb.c - plain C program with the Workbench startup path disabled (__nowbsupport). */
#include <stdio.h>

int main(void) { FILE *f = fopen("RAM:hello_wb.out", "a"); if (f) { fputs("hello_wb main reached\n", f); fclose(f); } return 0; }
