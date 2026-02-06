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

#include "BaseSatellite.h"

/**
 * \class Satellite
 * \brief Base class for MicroSat Satellite
 * \details This class controls the MicroSat satellite, holds its finite state machine as well as the relevant communication
 * services such as CSCP and CHP. Implementations of MicroSat satellites should inherit from this class.
 */
class Satellite : public BaseSatellite {
public:
    /**
     * \brief Constructor for a MicroSat Satellite
     *
     * \param group_name Name of the Constellation group
     * \param host_name Name of the Satellite
     */
    Satellite(const std::string& group_name, const std::string& host_name);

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
    virtual void running() override;

    /**
     * \brief Initialization transition action
     * \details This method should be overridden by satellite implementations to perform initialization
     *
     * \param config Configuration
     */
    virtual void initializing(Configuration& config) override;

    /**
     * \brief Launching transition action
     * \details This method should be overridden by satellite implementations to perform launching
     */
    virtual void launching() override;

    /**
     * \brief Landing transition action
     * \details This method should be overridden by satellite implementations to perform landing
     */
    virtual void landing() override;

    /**
     * \brief Reconfiguration transition action
     * \details This method should be overridden by satellite implementations to perform reconfiguration
     *
     * \param config Configuration
     */
    virtual void reconfiguring(const Configuration& config) override;

    /**
     * \brief Starting transition action
     * \details This method should be overridden by satellite implementations to perform starting
     *
     * \param run_identifier Run identifier string
     */
    virtual void starting(const std::string& run_identifier) override;

    /**
     * \brief Stopping transition action
     * \details This method should be overridden by satellite implementations to perform stopping
     */
    virtual void stopping() override;

    /**
     * \brief Interrupting transition action
     * \details This method should be overridden by satellite implementations to perform interrupting to SAFE mode
     */
    virtual void interrupting() override;

    /**
     * \brief Failure transition action
     * \details This method should be overridden by satellite implementations to perform failure to ERROR mode
     */
    virtual void failing() override;
};
