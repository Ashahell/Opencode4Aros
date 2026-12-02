#include <stdio.h>
#include <openssl/ssl.h>
int main(void){FILE*f=fopen("RAM:b.trace","a");if(f){fprintf(f,"b4 main\n");fclose(f);} printf("ossl=%d\n", OPENSSL_init_ssl(0,NULL)); printf("b4 ok\n"); return 0;}
