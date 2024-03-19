#include <utility>

#include "CHPStethoscope.h"

#define DEBUGLOG_DEFAULT_LOG_LEVEL_TRACE
#include <DebugLog.h>
#include <MsgPack.h>

CHPStethoscope::CHPStethoscope(std::function<void()> callback) : ZMTPSocket(Type::PUB, Type::SUB), callback_(callback) {}

bool CHPStethoscope::update() {
    // Check for pending heartbeats
    for(byte i = 0; i < 16; i++) {
        if(clients_[i] && clients_[i].connected() && clients_[i].available()) {
        }
    }
    return true;
}

void CHPStethoscope::handle_subscriptions(CHIRPManager::MessageType type, IPAddress addr, uint16_t port) {
    if(type == CHIRPManager::MessageType::OFFER) {
        // Check if we have this client already:
        for(byte i = 0; i < 16; i++) {
            if(clients_[i] && clients_[i].remoteIP() == addr && clients_[i].remotePort() == port) {
                LOG_DEBUG("Already established connection to this remote client");
                return;
            }
        }

        // Let's try to handshake:
        ZClient remote_satellite;
        remote_satellite.connect(addr, port);
        if(!perform_handshake(&remote_satellite)) {
            LOG_DEBUG("Handshake with remote client unsuccessful");
            return;
        }

        // All seems fine, let's store it
        for(byte i = 0; i < 16; i++) {
            if(!clients_[i]) {
                LOG_DEBUG("Added new remote client to slot", i);
                clients_[i] = remote_satellite;
                lives_[i] = 3;
                heartbeat_period_[i] = 0;
                last_heartbeat_[i] = 0;
            }
        }
    } else if(type == CHIRPManager::MessageType::DEPART) {
        // Handle DEPART
        for(byte i = 0; i < 16; i++) {
            if(clients_[i] && clients_[i].remoteIP() == addr && clients_[i].remotePort() == port) {
                LOG_DEBUG("Terminating established connection with remote client");
                clients_[i].stop();
                clients_[i] = ZClient();
                break;
            }
        }
    }
}
