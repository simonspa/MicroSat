#include "CHIRPManager.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>

CHIRPManager::CHIRPManager(UDP& udpclient) : udpclient_(&udpclient) {}

bool CHIRPManager::begin(uint16_t port) {
    udpclient_->begin(port);
    return true;
}

bool CHIRPManager::update() {
    receive_messages();
    return true;
}
