/* Authenticated, bounded editor-store exchange after RULES/READY. Included
 * after hs_lead(); never sends filenames, native pointers, or console code. */
enum BuilderHandshakePhase {
    BUILDER_NONE, BUILDER_WAIT_BEGIN, BUILDER_SEND_BEGIN, BUILDER_SEND_CHUNKS,
    BUILDER_WAIT_STORE_ACK, BUILDER_SEND_STORE_ACK, BUILDER_WAIT_GO,
    BUILDER_SEND_GO, BUILDER_WAIT_GO_ACK, BUILDER_SEND_GO_ACK, BUILDER_FINISHED
};
static enum BuilderHandshakePhase s_builder_phase;
static PcBuilderStoreTx s_builder_tx;
static PcBuilderStoreRx s_builder_rx;
static uint64_t s_builder_started_ms;
static uint32_t s_builder_tag;
static int32_t s_builder_start_frame;
static bool s_builder_guest_imported;
/* Session constant. Elapsed time uses the rollback frame, never a host timer. */
static uint32_t s_builder_calendar;
static bool s_builder_calendar_ready;

bool pc_net_stage_time_at(int32_t frame, uint32_t* seconds) {
    if (!seconds || !net.active || net.hs!=HS_DONE || !s_builder_calendar_ready) return false;
    *seconds=pc_stage_date_advance(s_builder_calendar,
                                 (int64_t)frame-s_builder_start_frame);
    return true;
}
bool pc_net_stage_time(uint32_t* seconds) {
    return pc_net_stage_time_at(pc_net_frame(),seconds) ||
           pc_net_record_stage_time(seconds);
}

static uint32_t builder_read32(const uint8_t* p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void builder_write32(uint8_t* p, uint32_t x) {
    p[0]=(uint8_t)(x>>24);p[1]=(uint8_t)(x>>16);p[2]=(uint8_t)(x>>8);p[3]=(uint8_t)x;
}
static void builder_failed(const char* reason) {
    pc_log_line("net: stage-store exchange failed: %s", reason);
    net.hs = HS_FAILED;
}
static void builder_reset(void) {
    /* Keep the guest session backing while its loaded editor/match is alive.
     * Restore local saves on the next character-select entry, before SSS. */
    s_builder_phase = BUILDER_NONE;
    memset(&s_builder_tx,0,sizeof s_builder_tx);
    memset(&s_builder_rx,0,sizeof s_builder_rx);
    s_builder_tag=0;s_builder_start_frame=-1;s_builder_started_ms=0;
    s_builder_calendar=0;s_builder_calendar_ready=false;
}

static void builder_authenticated(void) {
    if (!net.direct) { hs_done(); return; }
    if (s_builder_phase != BUILDER_NONE) return;
    /* RULES can arrive before guest_wait_match has run even once. Do not
     * acknowledge/drop the subsequent BEGIN while still marked HS_IDLE. */
    if (net.hs == HS_IDLE) s_hs_t0 = SDL_GetTicksNS();
    net.hs = HS_PENDING;
    s_builder_started_ms = SDL_GetTicks();
    s_builder_tag = (uint32_t)(s_nonce_local ^ s_nonce_peer ^ net.session);
    if (!s_builder_tag) s_builder_tag = 1;
    if (net.hs_host) {
        OSCalendarTime now;
        OSTicksToCalendarTime(OSGetTime(),&now);
        PcStageDate date={(unsigned)now.year,(unsigned)now.mon+1,(unsigned)now.mday,
                          (unsigned)now.hour,(unsigned)now.min,(unsigned)(now.sec>59?59:now.sec)};
        if (!pc_stage_date_encode(date,&s_builder_calendar)) {
            builder_failed("host calendar is out of range");return;
        }
        s_builder_calendar_ready=true;
        uint32_t size = 0;
        if (!grCustomEditNativeUseLocal() ||
            !grCustomEditNativeExport(s_builder_rx.data,PC_BUILDER_STORE_MAX,&size) ||
            !pc_builder_store_tx_init(&s_builder_tx,s_builder_rx.data,size,s_builder_tag,s_builder_started_ms)) {
            builder_failed("host editor store is unavailable");return;
        }
        s_builder_phase=BUILDER_SEND_BEGIN;
        pc_log_line("net: sharing host editor store (%u bytes)",size);
    } else {
        s_builder_phase=BUILDER_WAIT_BEGIN;
    }
}

static bool builder_in_progress(void) {
    return s_builder_phase != BUILDER_NONE && s_builder_phase != BUILDER_FINISHED;
}

static void builder_poll(void) {
    if (net.hs != HS_PENDING || !builder_in_progress()) return;
    if (pc_builder_store_expired(s_builder_started_ms,SDL_GetTicks())) {
        builder_failed("transfer timed out");return;
    }
    uint8_t packet[PC_BUILDER_STORE_PACKET];
    if (s_builder_phase==BUILDER_SEND_BEGIN) {
        builder_write32(packet,s_builder_tag);
        builder_write32(packet+4,s_builder_tx.size);
        memcpy(packet+8,s_builder_tx.digest,20);
        builder_write32(packet+28,s_builder_calendar);
        if (pc_net_send_reliable(REL_BUILDER_BEGIN,packet,32))
            s_builder_phase=BUILDER_SEND_CHUNKS;
    }
    if (s_builder_phase==BUILDER_SEND_CHUNKS) {
        size_t length;
        while ((length=pc_builder_store_tx_next(&s_builder_tx,packet,sizeof packet)) != 0) {
            if (!pc_net_send_reliable(REL_BUILDER_CHUNK,packet,(int)length)) return;
            if (!pc_builder_store_tx_advance(&s_builder_tx)) {builder_failed("sender range");return;}
        }
        if (pc_builder_store_tx_complete(&s_builder_tx)) s_builder_phase=BUILDER_WAIT_STORE_ACK;
    }
    if (s_builder_phase==BUILDER_SEND_STORE_ACK) {
        builder_write32(packet,s_builder_tag);memcpy(packet+4,s_builder_rx.digest,20);
        if (pc_net_send_reliable(REL_BUILDER_ACK,packet,24)) s_builder_phase=BUILDER_WAIT_GO;
    }
    if (s_builder_phase==BUILDER_SEND_GO) {
        /* Store transfer may take many seconds. Agree a NEW future frame. */
        s_builder_start_frame=net.tick_frame+hs_lead();
        builder_write32(packet,s_builder_tag);builder_write32(packet+4,(uint32_t)s_builder_start_frame);
        memcpy(packet+8,s_builder_tx.digest,20);
        if (pc_net_send_reliable(REL_BUILDER_GO,packet,28)) {
            net.start_frame=s_builder_start_frame;s_builder_phase=BUILDER_WAIT_GO_ACK;
        }
    }
    if (s_builder_phase==BUILDER_SEND_GO_ACK) {
        if (net.tick_frame>=s_builder_start_frame) {builder_failed("start acknowledgement expired");return;}
        builder_write32(packet,s_builder_tag);builder_write32(packet+4,(uint32_t)s_builder_start_frame);
        memcpy(packet+8,s_builder_rx.digest,20);
        if (pc_net_send_reliable(REL_BUILDER_GO_ACK,packet,28)) {
            s_builder_phase=BUILDER_FINISHED;hs_done();
        }
    }
}

static void builder_finish_receive(void) {
    if (!pc_builder_store_rx_complete(&s_builder_rx)) return;
    if (!grCustomEditNativeImport(s_builder_rx.data,s_builder_rx.size,true)) {
        builder_failed("host stage store did not validate");return;
    }
    s_builder_guest_imported=true;
    s_builder_phase=BUILDER_SEND_STORE_ACK;
    pc_log_line("net: host editor store validated and installed for this session (%u bytes)",s_builder_rx.size);
}

static void builder_message(uint8_t type,const uint8_t* payload,int len) {
    if (!net.direct || net.hs!=HS_PENDING || !s_nonce_peer || !net_key_ready() ||
        !builder_in_progress()) return;
    if (len<0) {builder_failed("invalid length");return;}
    if (type==REL_BUILDER_BEGIN) {
        if (net.hs_host || s_builder_phase!=BUILDER_WAIT_BEGIN || len!=32 ||
            builder_read32(payload)!=s_builder_tag ||
            !pc_builder_store_rx_init(&s_builder_rx,builder_read32(payload+4),payload+8,s_builder_tag,SDL_GetTicks())) {
            builder_failed("invalid store header");return;
        }
        s_builder_calendar=builder_read32(payload+28);
        s_builder_calendar_ready=true;
        builder_finish_receive(); /* empty stores complete without chunks */
    } else if (type==REL_BUILDER_CHUNK) {
        if (net.hs_host || s_builder_phase!=BUILDER_WAIT_BEGIN || !s_builder_rx.initialized) {
            builder_failed("unexpected store chunk");return;
        }
        PcBuilderStoreResult result=pc_builder_store_rx_receive(&s_builder_rx,payload,(size_t)len,SDL_GetTicks());
        if (result==PC_BUILDER_STORE_INVALID || result==PC_BUILDER_STORE_TIMEOUT || result==PC_BUILDER_STORE_DIGEST_MISMATCH) {
            builder_failed("invalid or damaged store chunk");return;
        }
        builder_finish_receive();
    } else if (type==REL_BUILDER_ACK) {
        if (!net.hs_host || s_builder_phase!=BUILDER_WAIT_STORE_ACK || len!=24 ||
            builder_read32(payload)!=s_builder_tag || memcmp(payload+4,s_builder_tx.digest,20)) {
            builder_failed("store acknowledgement mismatch");return;
        }
        s_builder_phase=BUILDER_SEND_GO;
    } else if (type==REL_BUILDER_GO) {
        int32_t start=len==28?(int32_t)builder_read32(payload+4):-1;
        if (net.hs_host || s_builder_phase!=BUILDER_WAIT_GO || len!=28 ||
            builder_read32(payload)!=s_builder_tag || memcmp(payload+8,s_builder_rx.digest,20) ||
            start<=net.tick_frame || (int64_t)start-net.tick_frame>RING*4) {
            builder_failed("invalid shared start");return;
        }
        net.start_frame=s_builder_start_frame=start;s_builder_phase=BUILDER_SEND_GO_ACK;
    } else if (type==REL_BUILDER_GO_ACK) {
        if (!net.hs_host || s_builder_phase!=BUILDER_WAIT_GO_ACK || len!=28 ||
            builder_read32(payload)!=s_builder_tag || (int32_t)builder_read32(payload+4)!=s_builder_start_frame ||
            memcmp(payload+8,s_builder_tx.digest,20) || net.tick_frame>=s_builder_start_frame) {
            builder_failed("shared start acknowledgement mismatch");return;
        }
        s_builder_phase=BUILDER_FINISHED;hs_done();
    }
}

void pc_net_builder_restore_local(void) {
    if (!net.active && s_builder_guest_imported && !pc_net_resim() &&
        grCustomEditNativeUseLocal()) {
        s_builder_guest_imported=false;
        pc_log_line("net: restored local editor store after shared session");
    }
}
