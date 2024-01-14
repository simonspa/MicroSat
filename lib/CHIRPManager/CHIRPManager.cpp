#include "CHIRPManager.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

#include <MD5Builder.h>

MD5Builder _md5;

std::string md5(std::string str) {
  _md5.begin();
  _md5.add(str.c_str());
  _md5.calculate();
  std::string hash(32, ' ');
  _md5.getChars(hash.data());
  return hash;
}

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

CHIRPManager::CHIRPManager(UDP& udpclient,
                           const std::string& group_name,
                           const std::string& host_name) : udpclient_(&udpclient), group_id_(md5(group_name)), host_id_(md5(host_name)) {
    LOG_DEBUG("Started CHIRPManager for host", host_name.c_str(), "(", host_id_.c_str(), ") in group", group_name.c_str(), "(", group_id_.c_str(), ")");
}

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
