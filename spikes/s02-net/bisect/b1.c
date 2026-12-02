#include <stdio.h>
#include <curl/curl.h>
int main(int argc, char **argv) { FILE *f = fopen("RAM:b.trace", "a"); if (f) { fprintf(f, "b1 main\n"); fclose(f); }
  CURLcode r = curl_global_init(CURL_GLOBAL_DEFAULT); f = fopen("RAM:b.trace", "a"); if (f) { fprintf(f, "b1 init=%d\n", r); fclose(f); }
  printf("b1 %s\n", curl_version()); return 0; }
