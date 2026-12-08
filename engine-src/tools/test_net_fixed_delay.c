#include "../src/pc/net_sync.c"
#include <stdio.h>
#include <stdarg.h>
#define check(c) do { if (!(c)) { fprintf(stderr,"line%d: %s\n",__LINE__,#c); exit(1); } } while(0)
struct NetSession net;
PadLibData HSD_PadLibData;
static bool fight;
static int announcements;
bool in_fight(void) { return fight; }
bool net_local_idle(void) { return true; }
uint64_t pc_sim_period_ns(void) { return 16666667; }
BOOL OSDisableInterrupts(void) { return true; }
BOOL OSRestoreInterrupts(BOOL enabled) { return enabled; }
void pc_log_line(const char* fmt, ...) { (void)fmt; }
bool pc_net_send_reliable(uint8_t type, const void* data, int size) {
    check(type == REL_DELAY && size == sizeof(DelayMsg));
    announcements++; (void)data; return true;
}
int main(void) {
    for (int local = 0; local < 2; local++) {
        for (int fixed = 0; fixed <= 4; fixed++) {
            memset(&net,0,sizeof net);
            sync_reset();
            net.local = local;
            net.hs = HS_DONE;
            net.delay_auto = true;
            net.fixed_fight_delay = fixed;
            net.delay = 8;
            net.delay_at = 600;
            net.delay_next = 7;
            fight = true;
            announcements = 0;
            for (int tick = 0; tick < 1200; tick++) {
                net.frame = tick;
                net.ping_us = tick % 2 ? 2000 : 500000;
                jitter_note(net.ping_us);
                net_delay_tick();
                time_sync();
                check(net.delay == fixed && net.delay_at == 0);
            }
            DelayMsg late_menu = {htonl(8),htonl(net.frame + 120)};
            net_delay_rel(&late_menu,sizeof late_menu);
            check(net.delay == fixed && net.delay_at == 0 && announcements == 0);
        }
    }
    /* Menus retain host-announced adaptive delay on a high latency link. */
    net.local = 0;
    net.delay = 2;
    net.ping_us = 150000;
    fight = false;
    for (net.frame = 1200; net.frame < 2100; net.frame++) time_sync();
    check(announcements > 0 && net.delay > 2);
    fight = true;
    net_delay_tick();
    check(net.delay == net.fixed_fight_delay);
    puts("PASS: fixed0..4 survives LAN/high RTT/jitter/stale menu messages on both peers; menu adaptation resumes");
}
