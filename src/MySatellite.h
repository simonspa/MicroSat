/**
 * @file
 * @brief MicroSat Example Satellite
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include <Satellite.h>

class MySatellite : public Satellite {
public:
    MySatellite(const std::string& group_name, const std::string& host_name);

protected:
    void running() override {};

    void initializing(const Configuration& config) override;
    void launching() override;
    void landing() override;
    void reconfiguring(const Configuration& config) override;
    void starting(const std::string& run_identifier) override;
    void stopping() override;
    void interrupting() override;
    void failing() override;
};
