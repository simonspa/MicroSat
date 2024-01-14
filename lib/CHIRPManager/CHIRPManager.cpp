#include "CHIRPManager.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

bool CHIRPManager::RegisteredService::operator<(const CHIRPManager::RegisteredService& other) const {
    // Sort first by service id
    if(identifier < other.identifier) {
        return true;
    }
    if(identifier > other.identifier) {
        return false;
    }
    // Then by port
    return port < other.port;
}

CHIRPManager::CHIRPManager(UDP& udpclient) : udpclient_(&udpclient) {}

bool CHIRPManager::begin(uint16_t port) {
    udpclient_->begin(port);
    return true;
}

bool CHIRPManager::update() {
    receive_messages();
    return true;
}

bool CHIRPManager::RegisterService(ServiceIdentifier service_id, uint16_t port) {
    const RegisteredService service {service_id, port};

    const auto insert_ret = registered_services_.insert(service);
    const bool actually_inserted = insert_ret.second;

    if(actually_inserted) {
        send_message(MessageType::OFFER, service);
    }
    return actually_inserted;
}

bool CHIRPManager::UnregisterService(ServiceIdentifier service_id, uint16_t port) {
    const RegisteredService service {service_id, port};

    const auto erase_ret = registered_services_.erase(service);
    const bool actually_erased = erase_ret > 0;

    if(actually_erased) {
        send_message(MessageType::DEPART, service);
    }
    return actually_erased;
}

void CHIRPManager::UnregisterServices() {
    for(auto service : registered_services_) {
        send_message(MessageType::DEPART, service);
    }
    registered_services_.clear();
}

void CHIRPManager::send_message(MessageType type, RegisteredService service) {

}
