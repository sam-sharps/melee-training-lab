#ifndef PC_PORT_MAPPING_H
#define PC_PORT_MAPPING_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PcPortMappingState {
    PC_PORT_MAPPING_IDLE,
    PC_PORT_MAPPING_SEARCHING,
    PC_PORT_MAPPING_MAPPED,
    PC_PORT_MAPPING_FAILED
} PcPortMappingState;

typedef struct PcPortMappingStatus {
    PcPortMappingState state;
    uint16_t local_port;
    uint16_t external_port;
    bool public_address;
    char external_ip[64];
    char address[96];
    char message[192];
} PcPortMappingStatus;

/* Called only after the UDP host socket is bound. No router I/O occurs on the
 * caller's thread. MAPPED confirms router configuration, not WAN reachability.
 * A failed request may still expose an address for manual port forwarding. */
void pc_port_mapping_start(uint16_t port);
void pc_port_mapping_stop(void);
void pc_port_mapping_get(PcPortMappingStatus* out);
/* Orderly exit: cancel and wait up to twenty seconds for ownership-checked cleanup.
 * A stalled router can leave its entry behind; any unfinished cleanup is logged. */
void pc_port_mapping_shutdown(void);

#ifdef __cplusplus
}
#endif
#endif
