/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pc/net_builder_store.h"
#include "pc/net_dht.h"
#include <string.h>

static bool valid_size(uint32_t size) { return size == 0 || size == PC_BUILDER_STORE_MAX; }
static void put32(uint8_t* p, uint32_t n) {
    p[0]=(uint8_t)(n>>24);p[1]=(uint8_t)(n>>16);p[2]=(uint8_t)(n>>8);p[3]=(uint8_t)n;
}
static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}
static uint32_t next_size(uint32_t size, uint32_t offset) {
    uint32_t left=size-offset;
    return left<PC_BUILDER_STORE_CHUNK ? left : PC_BUILDER_STORE_CHUNK;
}
bool pc_builder_store_expired(uint64_t started_ms, uint64_t now_ms) {
    return now_ms < started_ms || now_ms-started_ms >= PC_BUILDER_STORE_TIMEOUT_MS;
}
bool pc_builder_store_tx_init(PcBuilderStoreTx* t,const uint8_t* data,
                             uint32_t size,uint32_t tag,uint64_t now_ms) {
    if (!t) return false;
    memset(t,0,sizeof *t);
    if (!valid_size(size) || !tag || (size && !data)) return false;
    if(size) memcpy(t->data,data,size);
    t->size=size;t->tag=tag;t->started_ms=now_ms;t->initialized=true;
    pc_dht_sha1(t->data,size,t->digest);
    return true;
}
size_t pc_builder_store_tx_next(const PcBuilderStoreTx* t,uint8_t* out,size_t cap) {
    if(!t || !t->initialized || !out || t->offset>=t->size) return 0;
    uint32_t n=next_size(t->size,t->offset);
    if(cap<PC_BUILDER_STORE_HEADER+n) return 0;
    put32(out,t->tag);put32(out+4,t->offset);
    out[8]=(uint8_t)(n>>8);out[9]=(uint8_t)n;out[10]=out[11]=0;
    memcpy(out+PC_BUILDER_STORE_HEADER,t->data+t->offset,n);
    return PC_BUILDER_STORE_HEADER+n;
}
bool pc_builder_store_tx_advance(PcBuilderStoreTx* t) {
    if(!t || !t->initialized || t->offset>=t->size) return false;
    t->offset+=next_size(t->size,t->offset);
    return true;
}
bool pc_builder_store_tx_complete(const PcBuilderStoreTx* t) {
    return t && t->initialized && t->offset==t->size;
}
static PcBuilderStoreResult finish(PcBuilderStoreRx* r) {
    uint8_t actual[20];pc_dht_sha1(r->data,r->size,actual);
    r->result=memcmp(actual,r->digest,20)==0 ? PC_BUILDER_STORE_COMPLETE : PC_BUILDER_STORE_DIGEST_MISMATCH;
    return r->result;
}
bool pc_builder_store_rx_init(PcBuilderStoreRx* r,uint32_t size,
                             const uint8_t digest[20],uint32_t tag,uint64_t now_ms) {
    if(!r) return false;
    memset(r,0,sizeof *r);r->result=PC_BUILDER_STORE_INVALID;
    if(!valid_size(size) || !tag || !digest) return false;
    r->initialized=true;r->size=size;r->tag=tag;r->started_ms=now_ms;
    memcpy(r->digest,digest,20);r->result=PC_BUILDER_STORE_ACCEPTED;
    return size!=0 || finish(r)==PC_BUILDER_STORE_COMPLETE;
}
PcBuilderStoreResult pc_builder_store_rx_receive(PcBuilderStoreRx* r,
                            const uint8_t* p,size_t len,uint64_t now_ms) {
    if(!r || !r->initialized) return PC_BUILDER_STORE_INVALID;
    if(r->result>=PC_BUILDER_STORE_INVALID) return r->result;
    if(pc_builder_store_expired(r->started_ms,now_ms)) return r->result=PC_BUILDER_STORE_TIMEOUT;
    if(!p || len<PC_BUILDER_STORE_HEADER || len>PC_BUILDER_STORE_PACKET)
        return r->result=PC_BUILDER_STORE_INVALID;
    uint32_t tag=get32(p),offset=get32(p+4),n=(uint32_t)p[8]<<8 | p[9];
    if(tag!=r->tag || p[10] || p[11] || offset>=r->size ||
       offset%PC_BUILDER_STORE_CHUNK!=0 || n!=next_size(r->size,offset) ||
       len!=PC_BUILDER_STORE_HEADER+n || offset>r->offset)
        return r->result=PC_BUILDER_STORE_INVALID;
    if(offset<r->offset) {
        if(n>r->offset-offset || memcmp(r->data+offset,p+PC_BUILDER_STORE_HEADER,n))
            return r->result=PC_BUILDER_STORE_INVALID;
        return PC_BUILDER_STORE_DUPLICATE;
    }
    memcpy(r->data+offset,p+PC_BUILDER_STORE_HEADER,n);r->offset+=n;
    return r->offset==r->size ? finish(r) : PC_BUILDER_STORE_ACCEPTED;
}
bool pc_builder_store_rx_complete(const PcBuilderStoreRx* r) {
    return r && r->initialized && r->result==PC_BUILDER_STORE_COMPLETE;
}
