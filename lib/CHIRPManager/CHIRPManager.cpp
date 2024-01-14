#include "CHIRPManager.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

CHIRPManager::CHIRPManager(UDP* udpclient) : udpclient_(udpclient) {}

CHIRPManager& CHIRPManager::getInstanceImpl(UDP* udpclient) {
    static CHIRPManager instance{ udpclient };
    ASSERT(instance.udpclient_ != nullptr);
    return instance;
}

void CHIRPManager::init(UDP* udpclient) {
    LOG_TRACE("Initializing CHIRPManager");
    getInstanceImpl(udpclient);
}

bool CHIRPManager::begin(uint16_t port) {
    CHIRPManager::getInstance().udpclient_->begin(port);
    return true;
}

bool CHIRPManager::update() {
    CHIRPManager::getInstance().receive_messages();
    return true;
}
