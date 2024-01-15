#include "ZMTPSocket.h"

void ZMTPSocket::zmtp_recv(WiFiClient* client, zmtp_msg_t *msg) {
    client->readBytes((byte *)msg, 2);
    client->readBytes(msg->data, msg->size);
}

void ZMTPSocket::zmtp_send(WiFiClient* client, zmtp_msg_t *msg) {
    client->write((byte *)msg, msg->size + 2);
    client->flush();
}

void ZMTPSocket::print_bytes(int bytes, char* buf) {
    if (bytes) {
        char* line = new char[3 * bytes + 6];
        sprintf(line, "[%02d] ", bytes);
        for (int i=0;i<bytes;i++) {
            sprintf(line + i*3 + 5, "|%02X", buf[i]);
        }
        sprintf(line + bytes*3 + 5, "|");
        LOG_DEBUG(line);
    }
}

void ZMTPSocket::print_msg(zmtp_msg_t* msg) {
    print_bytes(msg->size, msg->data);
}
