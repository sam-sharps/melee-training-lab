/* Actual socket lifecycle, wire codec and receive gate; game/render stubs
 * are shared with the existing transport fixture. No game is launched. */
#define main resume_fixture_main
#include "test_net_resume.c"
#undef main
#include <sys/wait.h>

static int ui_opened, ui_closed;
static bool ui_continue;
static bool wait_ui(bool waiting) {
    if (waiting) {
        ui_opened++;
        if (ui_continue) s_remote_have = FRAME;
    } else ui_closed++;
    return ui_continue;
}
static int unused_port(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    sock_t probe = socket(AF_INET, SOCK_DGRAM, 0);
    assert(probe != SOCK_INVALID && bind(probe,(struct sockaddr*)&a,sizeof a) ==0);
    socklen_t len = sizeof a;
    assert(getsockname(probe,(struct sockaddr*)&a,&len) ==0);
    int port = ntohs(a.sin_port);
    sock_close(probe);
    return port;
}
static bool exchange_until_ready(void) {
    for (int i=0;i<2000;i++) {
        pc_net_poll();
        if (atomic_load(&s_direct_peer_ready) && s_remote_have >=1) return true;
        s_now +=1000000;
        usleep(1000);
    }
    return false;
}

static void inject(const void* data, size_t n, const struct sockaddr_storage* from) {
    uint8_t wire[512];
    memcpy(wire, data, n);
    net_mac_stamp(wire, n);
    rx_datagram(wire, (int)(n + NET_MAC_LEN), from, sizeof(struct sockaddr_in));
}
static struct sockaddr_storage endpoint(int port) {
    struct sockaddr_storage out = {0};
    struct sockaddr_in* a = (struct sockaddr_in*)&out;
    a->sin_family = AF_INET;
    a->sin_port = htons((uint16_t)port);
    a->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return out;
}

int main(void) {
    setup();
    net.hs = HS_IDLE;
    net.direct = true;
    s_direct_mode = 1;
    atomic_store(&s_direct_peer_ready, false);
    net.peer_len = 0;
    memset(&net.peer, 0, sizeof net.peer);
    struct sockaddr_storage a = endpoint(41001), b = endpoint(41002);
    DirectHello hello = {{'J', WIRE_VERSION, 0, 1}, {1,2,3,4,5,6,7,8}};
    Ack noise = {{'A', WIRE_VERSION, 0, 1}, 0, -1};
    wire_ack(&noise);
    inject(&noise, sizeof noise, &a);
    assert(!atomic_load(&s_direct_peer_ready) && net.peer_len == 0);
    inject(&hello, sizeof hello - 1, &a);
    hello.h.version--;
    inject(&hello, sizeof hello, &a);
    hello.h.version++;
    hello.h.player = 0;
    inject(&hello, sizeof hello, &a);
    hello.h.player = 1;
    hello.h.session = htonl(123);
    inject(&hello, sizeof hello, &a);
    hello.h.session = 0;
    assert(!atomic_load(&s_direct_peer_ready) && net.peer_len == 0);
    net_key_direct("fixture-secret");
    uint8_t unsigned_hello[sizeof hello + NET_MAC_LEN];
    memcpy(unsigned_hello,&hello,sizeof hello);
    memset(unsigned_hello + sizeof hello,0,NET_MAC_LEN);
    rx_datagram(unsigned_hello,sizeof unsigned_hello,&b,sizeof(struct sockaddr_in));
    assert(!atomic_load(&s_direct_peer_ready) && net.peer_len ==0 && s_rx_bad_mac ==1);
    net_key_clear();
    inject(&hello, sizeof hello, &a);
    assert(atomic_load(&s_direct_peer_ready) && addr_eq(&net.peer, &a));
    inject(&hello, sizeof hello, &b);
    assert(addr_eq(&net.peer, &a));
    inject(&noise, sizeof noise, &b);
    assert(addr_eq(&net.peer, &a));
    pc_net_disconnect();

    setup();
    s_direct_mode = 2;
    net.local = 1;
    net.remote = 0;
    net.hs = HS_IDLE;
    net.session = 0;
    net.peer = a;
    net.peer_len = sizeof(struct sockaddr_in);
    atomic_store(&s_direct_peer_ready, false);
    memcpy(s_direct_token, hello.token, sizeof s_direct_token);
    hello.h.player = 0;
    hello.h.session = htonl(SESSION);
    inject(&hello, sizeof hello, &b);
    assert(!atomic_load(&s_direct_peer_ready) && net.session == 0);
    hello.token[0] ^= 1;
    inject(&hello, sizeof hello, &a);
    assert(!atomic_load(&s_direct_peer_ready) && net.session == 0);
    hello.token[0] ^= 1;
    inject(&hello, sizeof hello, &a);
    assert(atomic_load(&s_direct_peer_ready) && net.session == SESSION);
    pc_net_disconnect();

    /* Public setup performs no socket work, rejects invalid ports, and the
     * configured fixed delay does not mutate an established session. */
    assert(!pc_net_host(0, 2));
    assert(!pc_net_join("127.0.0.1", 65536, 41000, 2));
    assert(!pc_net_host(41000, 5));
    assert(pc_net_host(41000, 2));
    assert(net.sock == SOCK_INVALID && !net.active);
    PcNetStatus status;
    pc_net_get_status(&status);
    assert(status.listening && !status.active && status.fixed_fight_delay == 2);
    net.fixed_fight_delay = 2;
    pc_net_set_input_delay(4);
    assert(net.fixed_fight_delay == 2 && s_configured_delay == 4);
    s_direct_request.mode = 0;

    /* A responsive wait pairs presentation entry/exit on success and cancel,
     * and never advances the simulation frame. */
    setup();
    s_direct_mode = 0;
    pc_net_set_wait_present(wait_ui);
    ui_continue = true;
    assert(wait_remote(FRAME));
    assert(ui_opened ==1 && ui_closed ==1 && net.frame ==FRAME);
    pc_net_disconnect();
    setup();
    ui_opened = ui_closed =0;
    ui_continue = false;
    assert(!wait_remote(FRAME));
    assert(ui_opened ==1 && ui_closed ==1 && net.frame ==FRAME && s_status ==PC_NET_PEER_LEFT);
    pc_net_set_wait_present(NULL);
    pc_net_disconnect();

    /* Separate native processes use real loopback UDP and the actual new
     * connect/listen/pinning paths. No simulation, graphics or SDL thread. */
    s_fixture_network_passthrough = true;
    int host_port = unused_port(), join_port = unused_port(), ready[2];
    assert(pipe(ready) ==0);
    pid_t child = fork();
    assert(child >=0);
    if (child ==0) {
        close(ready[0]);
        assert(connect_impl(SOCK_INVALID,"listening",0,0,0,host_port,1,2));
        assert(net.peer_len ==0 && net.direct && net.fixed_fight_delay ==2);
        assert(write(ready[1],"r",1) ==1);
        close(ready[1]);
        assert(exchange_until_ready());
        assert(net.local ==0 && atomic_load(&s_direct_peer_ready));
        usleep(10000); /* allow the peer to drain the last outgoing input */
        pc_net_disconnect();
        _exit(0);
    }
    close(ready[1]);
    char started;
    assert(read(ready[0],&started,1) ==1);
    close(ready[0]);
    assert(connect_impl(SOCK_INVALID,"127.0.0.1",(uint16_t)host_port,1,0,join_port,2,1));
    assert(exchange_until_ready() && net.local ==1 && net.session !=0);
    int child_status;
    assert(waitpid(child,&child_status,0) ==child && WIFEXITED(child_status) && WEXITSTATUS(child_status) ==0);
    pc_net_disconnect();
    puts("PASS: Host accepts only valid Join, endpoints/token pinned, bootstrap session byte order, setup bounds and next-session policy");
    puts("PASS: wait UI pairing/cancel preserves frame; real UDP Host/Join exchange in separate processes");
    return 0;
}
