/**
 * @file
 * @brief MicroSat ZMTP Socket implementation
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#include "ZMTPSocket.h"

#include "log.h"

#include <cstring>

ZMTPClient::ZMTPClient(const ZClient& other) : ZClient(other), active_(true) {
    endpoint_ = std::string(remoteIP().toString().c_str()) + ":" + std::to_string(remotePort());

    // Name defaults to endpoint until it is set explicitly:
    name_ = endpoint_;
}

int ZMTPClient::connect(IPAddress ip, uint16_t port) {
    endpoint_ = std::string(ip.toString().c_str()) + ":" + std::to_string(port);
    active_ = true;
    return ZClient::connect(ip, port);
}

bool ZMTPClient::disconnected() {
    // Unfortunately they seem to just vanish without requiring an explicit stopping. So we need another means to detect if
    // need to trigger log level recalculation - using an explicit active flag to keep track of previous state and compare to
    // connection status
    return active_ && !connected();
}

bool ZMTPClient::hasName() const {
    return has_name_;
}
void ZMTPClient::setName(const std::string& name) {
    name_ = name;
    has_name_ = true;
}
const std::string& ZMTPClient::getName() const {
    return name_;
}
const std::string& ZMTPClient::getEndpoint() const {
    return endpoint_;
}

bool ZMTPSocket::begin() {
    publisher_.begin();
    return true;
}

ZMTPClient ZMTPSocket::query_clients() {
    ZMTPClient new_client = publisher_.accept();
    if(new_client && perform_handshake(&new_client)) {
        return new_client;
    }
    return {};
}

bool ZMTPSocket::perform_handshake(ZMTPClient* client) {
    LOG(TRACE, "ZMTP", "Establishing connection with client at " + client->getEndpoint());

    // Send greeting (64 octets)
    static zmtp_greeting_t outgoing = {
        {0xFF, 0, 0, 0, 0, 0, 0, 0, 1, 0x7F},
        {3, 0},
        {'N', 'U', 'L', 'L', 0},
        {0},
        {0}
    };

    zmtp_greeting_t incoming;

    // Send our signature and read peer signature
    client->write(outgoing.signature, sizeof(outgoing.signature));
    int iBytes = client->readBytes(incoming.signature, sizeof(incoming.signature));
    if(iBytes != sizeof(outgoing.signature) || memcmp(outgoing.signature, incoming.signature, 10)) {
        LOG(WARNING, "ZMTP", "Incompatible ZMTP signature");
        return false;
    }
    LOG(TRACE, "ZMTP", "Verified ZMTP signature match");

    // Send and read versions - only compare major version
    client->write(outgoing.version, sizeof(outgoing.version));
    iBytes = client->readBytes(incoming.version, sizeof(incoming.version));
    if(iBytes != sizeof(outgoing.version) || outgoing.version[0] != incoming.version[0]) {
        LOG(WARNING, "ZMTP", "Incompatible ZMTP version received: " + std::to_string(incoming.version[0]));
        return false;
    }
    LOG(TRACE, "ZMTP", "Verified ZMTP version match");

    // Send and receive the remainder of the greeting
    client->write(outgoing.mechanism, sizeof(outgoing.mechanism));
    client->write(outgoing.as_server, sizeof(outgoing.as_server));
    client->write(outgoing.filler, sizeof(outgoing.filler));
    client->readBytes(incoming.mechanism, sizeof(incoming.mechanism));
    client->readBytes(incoming.as_server, sizeof(incoming.as_server));
    client->readBytes(incoming.filler, sizeof(incoming.filler));

    // Do NULL security handshake (0x4 for command, size 25)
    // clang-format off
    zmtp_msg_t handshake = {
        .flags = 0x4,
        .size = 25
    };
    // clang-format on

    // Outgoing message content:
    // command size (5) and command ("READY")
    // property size (11) and property ("Socket-Type")
    // filler (3x 0), value size (3) and value (e.g. "PUB")
    memcpy(handshake.data, "\x05\x52\x45\x41\x44\x59\x0B\x53\x6F\x63\x6B\x65\x74\x2D\x54\x79\x70\x65\x00\x00\x00", 21);
    append_outgoing_socket_type(handshake.data + 21);
    zmtp_send(client, &handshake);

    // Read handshake from subscriber
    zmtp_recv(client, &handshake);
    print_msg(&handshake);
    // Incoming message content:
    // command size (5) and command ("READY")
    // property size (11) and property ("Socket-Type")
    // filler (3x 0), value size (3) and value (e.g. "PUB")
    // property size (8) and property ("Identity")
    // filler (4x 0)

    if(handshake.size >= 25 && verify_incoming_socket_type(handshake.data + 22, handshake.size - 22)) {
        LOG(TRACE, "ZMTP", "Verified that remote peer has correct socket type, accepting.");
        return true;
    }

    return false;
}

bool ZMTPSocket::verify_incoming_socket_type(char* data, size_t length) {
    if(socket_in_ == Type::PUB) {
        return (length >= 3) && !std::memcmp(data, "PUB", 3);
    } else if(socket_in_ == Type::SUB) {
        return (length >= 3) && !std::memcmp(data, "SUB", 3);
    } else if(socket_in_ == Type::REQ) {
        return (length >= 3) && !std::memcmp(data, "REQ", 3);
    } else if(socket_in_ == Type::REP) {
        return (length >= 3) && !std::memcmp(data, "REP", 3);
    }

    return false;
}

void ZMTPSocket::append_outgoing_socket_type(void* data) {
    if(socket_out_ == Type::PUB) {
        memcpy(data, "\x03\x50\x55\x42", 4);
    } else if(socket_out_ == Type::SUB) {
        memcpy(data, "\x03\x53\x55\x42", 4);
    } else if(socket_out_ == Type::REQ) {
        memcpy(data, "\x03\x52\x45\x51", 4);
    } else if(socket_out_ == Type::REP) {
        memcpy(data, "\x03\x52\x45\x50", 4);
    }
}

void ZMTPSocket::zmtp_recv(ZMTPClient* client, zmtp_msg_t* msg) {
    client->readBytes((byte*)msg, 2);
    client->readBytes(msg->data, msg->size);
}

void ZMTPSocket::zmtp_send(ZMTPClient* client, zmtp_msg_t* msg) {
    client->write((byte*)msg, msg->size + 2);

    // Flush as soon as there is no SNDMORE flag
    if(!(msg->flags & 0x1)) {
        client->flush();
    }
}

void ZMTPSocket::print_bytes(int bytes, char* buf) {
    if(bytes) {
        char* line = new char[3 * bytes + 6];
        sprintf(line, "[%02d] ", bytes);
        for(int i = 0; i < bytes; i++) {
            sprintf(line + i * 3 + 5, "|%02X", buf[i]);
        }
        sprintf(line + bytes * 3 + 5, "|");
        LOGS(TRACE, "ZMTP", line);
    }
}

void ZMTPSocket::print_msg(zmtp_msg_t* msg) {
    print_bytes(msg->size, msg->data);
}
