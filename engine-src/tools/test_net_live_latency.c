#include "../src/pc/net_sim.c"
#include <pthread.h>
#include <stdio.h>
#include <stdarg.h>
#define check(c) do { if (!(c)) { fprintf(stderr,"line%d: %s\n",__LINE__,#c); exit(1); } } while(0)
struct NetSession net;
static uint64_t now = 1000000000ull;
static int sent;
Uint64 SDL_GetTicksNS(void) { return now; }
uint64_t pc_sim_period_ns(void) { return 16666667; }
void net_mac_stamp(void* data, size_t n) { memset((uint8_t*)data+n,0,NET_MAC_LEN); }
int net_sendto(const void* data, size_t n) { sent++; (void)data; return (int)n; }
void pc_log_line(const char* fmt, ...) { (void)fmt; }
static void* controls(void* unused) {
    (void)unused;
    for (int i=0;i<100000;i++) {
        pc_net_set_simulated_latency(17,91);
        pc_net_set_simulated_latency(233,3);
    }
    return NULL;
}
int main(void) {
    int delay,jitter;
    pc_net_set_simulated_latency(-1,1000);
    sim_status(&delay,&jitter);
    check(delay == 0 && jitter == 100);
    pc_net_set_simulated_latency(1000,-1);
    sim_status(&delay,&jitter);
    check(delay == 250 && jitter == 0);
    sim_env(41000);
    sim_reset();
    uint8_t packet[8] = {'A'};
    pc_net_set_simulated_latency(100,0);
    tx(packet,sizeof packet);
    check(sent == 0);
    pc_net_set_simulated_latency(0,0);
    tx(packet,sizeof packet);
    check(sent == 1); /* new setting applies without waiting for a new session */
    now += 99000000;
    tx_flush();
    check(sent == 1); /* changing sliders does not rewrite a held deadline */
    now += 1000000;
    tx_flush();
    check(sent == 2);
    pc_net_set_simulated_latency(250,100);
    for (int i=0;i<200;i++) tx(packet,sizeof packet);
    for (int i=0;i<200;i++) check(s_held[i].release_ns >= now +150000000 && s_held[i].release_ns <= now+350000000);
    now +=350000000;
    tx_flush();
    check(sent ==202);
    pc_net_set_simulated_latency(17,91);
    pthread_t worker;
    check(pthread_create(&worker,NULL,controls,NULL) ==0);
    for (int i=0;i<200000;i++) {
        sim_status(&delay,&jitter);
        check((delay ==17 && jitter ==91) || (delay ==233 && jitter ==3));
    }
    check(pthread_join(worker,NULL) ==0);
    puts("PASS: bounded live latency/jitter, preserved held deadlines, bounded release and atomic paired controls");
}
