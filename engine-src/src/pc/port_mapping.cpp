#include "port_mapping.h"
#include "port_mapping_service.hpp"

#ifdef _WIN32
#include <winsock2.h>
#endif
#include <miniupnpc.h>
#include <upnpcommands.h>
#include <cstdlib>

namespace {
class MiniRouter final : public pc_upnp::Router {
    UPNPUrls urls_{};
    IGDdatas data_{};
#ifdef _WIN32
    bool winsock_ = false;
#endif
public:
    MiniRouter() {
#ifdef _WIN32
        WSADATA data;
        winsock_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#endif
    }
    ~MiniRouter() override {
        FreeUPNPUrls(&urls_);
#ifdef _WIN32
        if (winsock_) WSACleanup();
#endif
    }
    bool discover(std::string& ip, std::string& error) override {
#ifdef _WIN32
        if (!winsock_) {
            error = "UPnP network setup failed. Use manual port forwarding.";
            return false;
        }
#endif
        int discovery_error = 0;
        UPNPDev* devices = upnpDiscover(1500, nullptr, nullptr,
                                       UPNP_LOCAL_PORT_ANY, 0, 2, &discovery_error);
        if (!devices) {
            error = "UPnP router not found. Use manual port forwarding.";
            return false;
        }
        char local[64]{}, external[64]{};
        const int result = UPNP_GetValidIGD(devices, &urls_, &data_, local,
                                          sizeof(local), external, sizeof(external));
        freeUPNPDevlist(devices);
        local_address = local;
        ip = external;
        if (result != UPNP_CONNECTED_IGD && result != UPNP_PRIVATEIP_IGD) {
            error = "UPnP router unavailable. Use manual port forwarding.";
            return false;
        }
        if (!urls_.controlURL || !data_.first.servicetype[0] || local_address.empty()) {
            error = "UPnP router setup failed. Use manual port forwarding.";
            return false;
        }
        if (ip.empty() && external_ip(ip) != 0) {
            error = "UPnP could not find your public address. Use manual port forwarding.";
            return false;
        }
        return true;
    }
    int external_ip(std::string& ip) override {
        char external[64]{};
        const int result = UPNP_GetExternalIPAddress(urls_.controlURL,
                                                    data_.first.servicetype, external);
        ip = external;
        return result;
    }
    int query(uint16_t port, pc_upnp::Mapping& mapping) override {
        const auto number = std::to_string(port);
        char client[16]{}, internal[6]{}, description[128]{}, enabled[4]{}, lease[16]{};
        const int result = UPNP_GetSpecificPortMappingEntryExt(urls_.controlURL,
            data_.first.servicetype, number.c_str(), "UDP", nullptr,
            client, internal, description, sizeof(description), enabled, lease);
        mapping = {client, internal, description, enabled[0] == '1',
                   static_cast<unsigned>(std::strtoul(lease, nullptr, 10))};
        return result;
    }
    int add(uint16_t port, const std::string& description, unsigned seconds) override {
        const auto number = std::to_string(port);
        const auto lease = std::to_string(seconds);
        return UPNP_AddPortMapping(urls_.controlURL, data_.first.servicetype,
            number.c_str(), number.c_str(), local_address.c_str(),
            description.c_str(), "UDP", nullptr, lease.c_str());
    }
    int remove(uint16_t port) override {
        const auto number = std::to_string(port);
        return UPNP_DeletePortMapping(urls_.controlURL, data_.first.servicetype,
                                      number.c_str(), "UDP", nullptr);
    }
};
pc_upnp::Service& service() {
    // The main shutdown hook can run after C++ static destructors. Retain this
    // tiny owner until process exit and join its worker explicitly from main.
    static auto* instance = new pc_upnp::Service([] { return std::make_unique<MiniRouter>(); });
    return *instance;
}
}
extern "C" void pc_port_mapping_start(uint16_t port) {
    // Automated netplay tests must opt out explicitly to avoid changing the
    // developer's router while exercising unrelated host-session behavior.
    const char* disabled = std::getenv("MELEE_UPNP_DISABLE");
    if (disabled && disabled[0] == '1' && disabled[1] == '\0') {
        service().stop();
        return;
    }
    service().start(port);
}
extern "C" void pc_port_mapping_stop(void) { service().stop(); }
extern "C" void pc_port_mapping_shutdown(void) { service().shutdown(); }
extern "C" void pc_port_mapping_get(PcPortMappingStatus* out) {
    if (out) *out = service().snapshot();
}
