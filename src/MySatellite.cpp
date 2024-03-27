#include "MySatellite.h"
#include "CMDPPublisher.h"

MySatellite::MySatellite(const std::string& host_name, NTPClient* ntp_client) : Satellite(host_name, ntp_client) {};

void MySatellite::on_initialize(int param) {
    CMDPLOG(INFO, "SATELLITE", "Houston, this is MySatellite initializing");
}

void MySatellite::on_launch(int param) {
    CMDPLOG(INFO, "SATELLITE", "Houston, this is MySatellite launching");
}

void MySatellite::on_land(int param) {
    CMDPLOG(INFO, "SATELLITE", "Houston, this is MySatellite landing");
}

void MySatellite::on_reconfigure(int param) {
    CMDPLOG(INFO, "SATELLITE", "Houston, this is MySatellite reconfiguring");
}

void MySatellite::on_start(int param) {
    CMDPLOG(INFO, "SATELLITE", "Houston, this is MySatellite starting");
}

void MySatellite::on_stop(int param) {
    CMDPLOG(INFO, "SATELLITE", "Houston, this is MySatellite stopping");
}

void MySatellite::on_interrupt(int param) {
    CMDPLOG(WARNING, "SATELLITE", "Houston, you have a problem, going into SAFE mode");
}

void MySatellite::on_failure(int param) {
    CMDPLOG(CRITICAL, "SATELLITE", "Houston, we have a problem, going into ERROR state");
}
