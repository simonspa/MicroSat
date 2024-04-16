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
    void starting(uint32_t run) override;
    void stopping() override;
    void interrupting() override;
    void failing() override;
};
