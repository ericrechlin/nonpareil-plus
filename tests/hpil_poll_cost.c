/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Cost of servicing an attached, idle virtual HP-IL TCP loop at Maximum
   speed: a 41CX with HPIL.MOD runs LBL "LP" 1 + GTO "LP" for a fixed wall
   time through np_tick, with no link or with a link to an idle echo peer
   (a loop member that only passes frames on). Reports emulated
   instructions per wall second and the process's user/system CPU time.
   usage: np-hpil-poll-cost <41cx.kml> <HPIL.MOD> <nolink|link> <seconds> <work dir> */
#include "app.h"
#include "elapsed_time_us.h"
#include "hpil_tcp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
static np_app *a;
static int to_peer = -1, from_peer = -1;
static volatile int stop;
static unsigned long echoed;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static void *echo(void *unused) {
  (void)unused;
  while (!stop) {
    fd_set r; FD_ZERO(&r); FD_SET(to_peer, &r);
    struct timeval t = {0, 20000};
    if (select(to_peer + 1, &r, NULL, NULL, &t) > 0) {
      unsigned char b[512];
      ssize_t n = recv(to_peer, b, sizeof b, 0);
      if (n <= 0) break;
      CHECK(send(from_peer, b, (size_t)n, 0) == n);
      echoed += (unsigned long)n / 2;
    }
  }
  return NULL;
}
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void alpha(const char *s) { key(4); for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); } key(4); }
static double seconds(struct timeval t) { return t.tv_sec + t.tv_usec / 1e6; }
int main(int argc, char **argv) {
  if (argc != 6) return 2;
  bool link = !strcmp(argv[3], "link");
  double wall = atof(argv[4]);
  CHECK(!chdir(argv[5]));
  a = np_open(argv[1]);
  CHECK(a && np_module_load(a, argv[2]));
  sim_advance(a->sim, 200000);
  key(1); sim_advance(a->sim, 200000); key(1); sim_advance(a->sim, 400000);
  static const unsigned char raw[] = {0xc0, 0, 0xf3, 0, 'L', 'P', 0x11, 0x40, 0x1d, 0xf2, 'L', 'P', 0xc0, 0, 0x0d};
  FILE *f = fopen("lp.raw", "wb");
  CHECK(f && fwrite(raw, 1, sizeof raw, f) == sizeof raw);
  fclose(f);
  CHECK(np_hp41_import_raw(a, "lp.raw"));
  pthread_t thread;
  if (link) {
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(!bind(listener, (struct sockaddr *)&addr, sizeof addr) && !listen(listener, 1));
    socklen_t len = sizeof addr;
    CHECK(!getsockname(listener, (struct sockaddr *)&addr, &len));
    a->hpil_link = np_hpil_tcp_open(a->sim, a->hpil_chip, "127.0.0.1", ntohs(addr.sin_port), 0);
    CHECK(a->hpil_link);
    to_peer = accept(listener, NULL, NULL);
    from_peer = socket(AF_INET, SOCK_STREAM, 0);
    addr.sin_port = htons(np_hpil_tcp_port(a->hpil_link));
    CHECK(!connect(from_peer, (struct sockaddr *)&addr, sizeof addr));
    close(listener);
    for (int i = 0; i < 2000 && !strstr(np_hpil_tcp_status(a->hpil_link), "Connected"); i++) { np_hpil_tcp_poll(a->hpil_link); usleep(1000); }
    CHECK(strstr(np_hpil_tcp_status(a->hpil_link), "Connected"));
    CHECK(!pthread_create(&thread, NULL, echo, NULL));
  }
  key(32); alpha("LP");                              /* XEQ "LP": runs until stopped */
  CHECK(np_set_speed(a, 0));                          /* Maximum */
  struct rusage r0, r1;
  getrusage(RUSAGE_SELF, &r0);
  uint64_t c0 = sim_get_cycle_count(a->sim), t0 = get_elapsed_time_us();
  while (get_elapsed_time_us() - t0 < (uint64_t)(wall * 1e6)) np_tick(a, 1.0 / 60);
  uint64_t c1 = sim_get_cycle_count(a->sim), t1 = get_elapsed_time_us();
  getrusage(RUSAGE_SELF, &r1);
  double w = (t1 - t0) / 1e6;
  double user = seconds(r1.ru_utime) - seconds(r0.ru_utime), sys = seconds(r1.ru_stime) - seconds(r0.ru_stime);
  printf("%-6s %.2f s wall: %.0f instructions/s, user %.2f s, sys %.2f s (%.0f%% sys), frames echoed %lu, link [%s]\n",
         argv[3], w, (c1 - c0) / w, user, sys, 100 * sys / (user + sys), echoed,
         link ? np_hpil_tcp_status(a->hpil_link) : "none");
  stop = 1;
  if (link) pthread_join(thread, NULL);
  np_close(a);
  return 0;
}
