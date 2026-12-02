#include <stdio.h>
#include <sys/socket.h>
#include <netdb.h>
int main(void){FILE*f=fopen("RAM:b.trace","a");if(f){fprintf(f,"b3 main\n");fclose(f);} int s=socket(AF_INET,SOCK_STREAM,0); printf("sock=%d\n",s); struct hostent*h=gethostbyname("localhost"); printf("h=%p\n",(void*)h); printf("b3 ok\n"); return 0;}
