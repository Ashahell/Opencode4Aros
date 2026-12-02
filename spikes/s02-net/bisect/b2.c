#include <stdio.h>
#include <pthread.h>
static void *th(void*a){return a;}
int main(void){FILE*f=fopen("RAM:b.trace","a");if(f){fprintf(f,"b2 main\n");fclose(f);} pthread_t t; pthread_create(&t,0,th,0); pthread_join(t,0); printf("b2 ok\n"); return 0;}
