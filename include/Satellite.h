/**
 * @file
 * @brief MicroSat Satellite Base Class
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include <array>
#include <map>
#include <set>
#include <stdint.h>
#include <string>

#include <NTPClient.h>
#include <WiFiUdp.h>

#include "chirp/CHIRPManager.h"
#include "config/Configuration.h"
#include "cscp/CSCPServer.h"
#include "fsm/FSM.h"
#include "heartbeat/CHPBeater.h"
#include "heartbeat/CHPStethoscope.h"

/**
 * \class Satellite
 * \brief Base class for MicroSat Satellite
 * \details This class controls the MicroSat satellite, holds its finite state machine as well as the relevant communication
 * services such as CSCP and CHP. Implementations of MicroSat satellites should inherit from this class.
 */
class Satellite {
private:
    /**
     * \class Trigger
     * \brief FSM trigger definitions
     * \details This class contains all FSM trigger values, also the ones for transitions not exposed to the user.
     */
    enum class Trigger : int {
        TRG_INITIALIZE = 1,
        TRG_LAUNCH = 2,
        TRG_LAND = 3,
        TRG_RECONFIGURE = 4,
        TRG_START = 5,
        TRG_STOP = 6,
        TRG_INTERRUPT = 7,
        TRG_FAILURE = 8,
        TRG_RECOVER = 9,
        TRG_RESET = 10,
    };

    /**
     * Map of transition names and their triggers exposed to the command server. These transitions can be triggered remotely.
     */
    std::map<std::string, Trigger> transitions {
        {"initialize",  Satellite::Trigger::TRG_INITIALIZE },
        {"launch",      Satellite::Trigger::TRG_LAUNCH     },
        {"land",        Satellite::Trigger::TRG_LAND       },
        {"reconfigure", Satellite::Trigger::TRG_RECONFIGURE},
        {"start",       Satellite::Trigger::TRG_START      },
        {"stop",        Satellite::Trigger::TRG_STOP       },
        {"recover",     Satellite::Trigger::TRG_RECOVER    },
        {"reset",       Satellite::Trigger::TRG_RESET      },
    };

public:
    /**
     * \brief Constructor for a MicroSat Satellite
     *
     * \param group_name Name of the Constellation group
     * \param host_name Name of the Satellite
     */
    Satellite(const std::string& group_name, const std::string& host_name);

    /**
     * \brief Start the Satellite
     * \details This method starts the CSCP server and heartbeating and should be called in the setup() function of the main
     * program.
     * \return Boolean indicating the success of the operation
     */
    void begin();

    /**
     * \brief Updating of the Satellite
     * \details This method handles all recurring actions such as command processing, heartbeating and FSM state changes and
     * therefore needs to be called in every iteration of the main program loop() function.
     *
     * \return Boolean indicating the success of the operation (command processed or heartbeat sent)
     */
    bool update();

    /**
     * \brief Return port on which the CSCP command server listens
     * \return Command port
     */
    uint16_t getCommandPort() { return cscp_server_.getPort(); }

    /**
     * \brief Return port on which the CHP heartbeating service listens for subscriptions
     * \return Heartbeat port
     */
    uint16_t getHeartbeatPort() { return chp_heartbeats_.getPort(); }

    /**
     * \brief Return name of the satellite
     * \return Name
     */
    std::string getName() const { return cscp_server_.getCanonicalName(); };

    /**
     * \brief Return version of the satellite
     * \details This version is auto-generated from git describe by the build system
     * \return Version string
     */
    std::string getVersion() const { return std::string(GIT_VERSION); };

    /**
     * \brief Returns human-readable name of the current state
     * \return State
     */
    std::string getState() const { return fsm_.getState()->getName(); };

    /**
     * \brief Returns state code of the current state
     * \return State
     */
    uint8_t getStateCode() const { return fsm_.getState()->getCode(); };

    /**
     * \brief Returns current satellite status string
     * \return Status
     */
    std::string getStatus() const { return status_; }

    /**
     * \brief Sets the current satellite status string
     *
     * \param status Status string
     */
    void setStatus(const std::string& status) { status_ = status; }

    /**
     * \brief Invoke the interrupt transition to move to SAFE state
     * \details This transition cannot be triggered via CSCP server but only from the satellite code directly
     *
     * \param status Status message providing additional information on the reason of the interrupt
     */
    void interrupt(const std::string& status);

    /**
     * \brief Invoke the failure transition to move to ERROR state
     * \details This transition cannot be triggered via CSCP server but only from the satellite code directly
     *
     * \param status Status message providing additional information on the reason of the failure
     */
    void fail(const std::string& status);

protected:
    /**
     * \brief Enable reconfiguration transition for this satellite
     * \details This transition is optional and needs to be activated by the satellite
     */
    void enable_reconfiguration();

    /**
     * \brief The state callback for the RUN state of the satellite
     * \details This method should be overridden by satellite implementations and perform the actual measurement
     */
    virtual void running() {};

    /**
     * \brief Initialization transition action
     * \details This method should be overridden by satellite implementations to perform initialization
     *
     * \param config Configuration
     */
    virtual void initializing(Configuration& config) {};

    /**
     * \brief Launching transition action
     * \details This method should be overridden by satellite implementations to perform launching
     */
    virtual void launching() {};

    /**
     * \brief Landing transition action
     * \details This method should be overridden by satellite implementations to perform landing
     */
    virtual void landing() {};

    /**
     * \brief Reconfiguration transition action
     * \details This method should be overridden by satellite implementations to perform reconfiguration
     *
     * \param config Configuration
     */
    virtual void reconfiguring(const Configuration& config) {};

    /**
     * \brief Starting transition action
     * \details This method should be overridden by satellite implementations to perform starting
     *
     * \param run_identifier Run identifier string
     */
    virtual void starting(const std::string& run_identifier) {};

    /**
     * \brief Stopping transition action
     * \details This method should be overridden by satellite implementations to perform stopping
     */
    virtual void stopping() {};

    /**
     * \brief Interrupting transition action
     * \details This method should be overridden by satellite implementations to perform interrupting to SAFE mode
     */
    virtual void interrupting() {};

    /**
     * \brief Failure transition action
     * \details This method should be overridden by satellite implementations to perform failure to ERROR mode
     */
    virtual void failing() {};

private:
    /**
     * \brief Command handler method of the satellite which initiates FSM transitions or executes commands and returns a
     * response to the CSCP server. This method is passed as callback to the CSCP server.
     *
     * \param command Command string to be executed
     * \param payload Possible payload of the command
     * \return Reply message type and verb string
     */
    std::tuple<CSCPServer::MessageType, std::string, std::optional<CSCPServer::Payload>>
    handleCommand(const std::string& command, const CSCPServer::Payload& payload);

    /** Transition callbacks for sorting parameters and calling virtual methods */
    bool on_initialize(const CSCPServer::Payload& payload);
    bool on_launch(const CSCPServer::Payload&);
    bool on_land(const CSCPServer::Payload&);
    bool on_reconfigure(const CSCPServer::Payload& payload);
    bool on_start(const CSCPServer::Payload& payload);
    bool on_stop(const CSCPServer::Payload&);
    bool on_interrupt(const CSCPServer::Payload&);
    bool on_failure(const CSCPServer::Payload&);

    std::function<void(bool, IPAddress, uint16_t)> getHeartbeatCallback();

    std::string canonical_name_;

    // CHIRP manager
    CHIRPManager chirper_;

    // Command receiver
    CSCPServer cscp_server_;
    // Finite state machine
    FSM fsm_;
    // Heartbeat generator & listener:
    CHPBeater chp_heartbeats_;
    CHPStethoscope chp_listener_;

    // UDP connection for NTP client
    WiFiUDP ntp_udp_;
    NTPClient time_client_;

    // Status string
    std::string status_ {};
    bool can_reconfigure_ {false};
    std::string run_identifier_ {};
    Configuration config_ {};

    // Steady states:
    FSM::State NEW {"NEW", 0x10};
    FSM::State INIT {"INIT", 0x20};
    FSM::State ORBIT {"ORBIT", 0x30};
    FSM::State RUN {"RUN", 0x40, &Satellite::running, this};
    FSM::State SAFE {"SAFE", 0xE0};
    FSM::State ERROR {"ERROR", 0xF0};
};
