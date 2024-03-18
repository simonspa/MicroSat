#include <Satellite.h>

class MySatellite : public Satellite {
public:
    MySatellite(const std::string& host_name = "", NTPClient* ntp_client = nullptr);

protected:
    void running() override {};

    void on_initialize(int param) override;
    void on_launch(int param) override;
    void on_land(int param) override;
    void on_reconfigure(int param) override;
    void on_start(int param) override;
    void on_stop(int param) override;
    void on_interrupt(int param) override;
    void on_failure(int param) override;
};
