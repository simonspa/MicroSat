#include <Satellite.h>

class MySatellite : public Satellite {
public:
    MySatellite(const std::string& host_name = "");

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
