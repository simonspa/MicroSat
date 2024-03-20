#include "MySatellite.h"

MySatellite::MySatellite(const std::string& host_name, NTPClient* ntp_client) : Satellite(host_name, ntp_client) {};

void MySatellite::on_initialize(int param) {
    LOG_INFO("Houston, this is MySatellite initializing");
}

void MySatellite::on_launch(int param) {
    LOG_INFO("Houston, this is MySatellite launching");
}

void MySatellite::on_land(int param) {
    LOG_INFO("Houston, this is MySatellite landing");
}

void MySatellite::on_reconfigure(int param) {
    LOG_INFO("Houston, this is MySatellite reconfiguring");
}

void MySatellite::on_start(int param) {
    LOG_INFO("Houston, this is MySatellite starting");
}

void MySatellite::on_stop(int param) {
    LOG_INFO("Houston, this is MySatellite stopping");
}

void MySatellite::on_interrupt(int param) {
    LOG_WARN("Houston, you have a problem, going into SAFE mode");
}

void MySatellite::on_failure(int param) {
    LOG_ERROR("Houston, we have a problem, going into ERROR state");
}
