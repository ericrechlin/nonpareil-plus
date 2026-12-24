/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdlib.h>
#include <time.h>
int main(int argc,char **argv) {
  if(argc<2)return 2;
  np_app *app=np_open(argv[1]);if(!app)return 1;
  sim_advance(app->sim,10000);np_render(app);
  const int count=10000;
  clock_t start=clock();
  for(int i=0;i<count;i++)np_render(app);
  double cached=1000.0*(clock()-start)/CLOCKS_PER_SEC;
  start=clock();
  for(int i=0;i<count;i++) {
#ifdef NP_BENCH_CACHE
    app->dirty=true;
#endif
    np_render(app);
  }
  double forced=1000.0*(clock()-start)/CLOCKS_PER_SEC;
  printf("%d unchanged frames: %.3f ms CPU; %d forced frames: %.3f ms CPU\n",count,cached,count,forced);
  np_close(app);return 0;
}
