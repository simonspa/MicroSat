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
    ZMTPFrame handshake = {
        .flags = 0x4,
        .size = 25
    };
    // clang-format on

    // Outgoing message content:
    // command size (5) and command ("READY")
    // property size (11) and property ("Socket-Type")
    // filler (3x 0), value size (3) and value (e.g. "PUB")
    handshake.data = (char*)malloc(sizeof(char) * handshake.size);
    handshake.greedy = true;
    memcpy(handshake.data, "\x05\x52\x45\x41\x44\x59\x0B\x53\x6F\x63\x6B\x65\x74\x2D\x54\x79\x70\x65\x00\x00\x00", 21);
    append_outgoing_socket_type(handshake.data + 21);
    handshake.send(client);

    // Read handshake from subscriber
    handshake.recv(client);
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
        return ((length == 3) && !std::memcmp(data, "PUB", 3)) || ((length == 4) && !std::memcmp(data, "XPUB", 4));
    } else if(socket_in_ == Type::SUB) {
        return ((length == 3) && !std::memcmp(data, "SUB", 3)) || ((length == 4) && !std::memcmp(data, "XSUB", 4));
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

void ZMTPSocket::ZMTPFrame::recv(ZMTPClient* client) {
    // Read flags
    client->readBytes(&this->flags, 1);

    // Read size
    if(this->flags & 0x2) {
        // Beware, size_t is 32bit, so we need to read 64bit before down-casting.
        // No point in using 64bit as length, we don't have that much memory anyway.
        uint64_t length;
        client->readBytes(reinterpret_cast<char*>(&length), 8);
        this->size = static_cast<size_t>(ntohll(length));
    } else {
        uint8_t sz;
        client->readBytes(&sz, 1);
        this->size = sz;
    }

    // Free previously allocated memory, if any:
    if(greedy && this->data) {
        free(this->data);
    }

    this->data = (char*)malloc(sizeof(char) * this->size);
    this->greedy = true;
    client->readBytes(this->data, this->size);
}

void ZMTPSocket::ZMTPFrame::send(ZMTPClient* client) {
    // Write flags
    client->write(&this->flags, 1);

    // Send size:
    if(this->flags & 0x2) {
        // Swap for network byte order (big-endian) after casting up to 64bit:
        auto swp = htonll(static_cast<uint64_t>(this->size));
        client->write(reinterpret_cast<char*>(&swp), 8);
    } else {
        auto sz = static_cast<uint8_t>(this->size);
        client->write(&sz, 1);
    }

    // Write data
    client->write(this->data, this->size);

    // Flush as soon as there is no SNDMORE flag
    if(!(this->flags & 0x1)) {
        client->flush();
    }
}

void ZMTPSocket::print_bytes(int bytes, const char* buf) {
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

void ZMTPSocket::print_msg(ZMTPFrame* msg) {
    print_bytes(msg->size, msg->data);
}
