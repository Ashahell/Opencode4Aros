#include <stdio.h>
#include <jansson.h>
int main(void){FILE*f=fopen("RAM:b.trace","a");if(f){fprintf(f,"b5 main\n");fclose(f);} json_t*j=json_loads("{\"a\":1}",0,NULL); printf("j=%p\n",(void*)j); printf("b5 ok\n"); return 0;}
