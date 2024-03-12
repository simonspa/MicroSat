#include "ZMTPSocket.h"

bool ZMTPSocket::begin() {
    publisher_.begin();
    return true;
}

ZClient ZMTPSocket::query_clients() {
    ZClient new_client = publisher_.accept();
    if(new_client) {
        LOG_DEBUG("Received connection from client at", new_client.remoteIP(), ":", new_client.remotePort());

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
        new_client.write(outgoing.signature, sizeof(outgoing.signature));
        int iBytes = new_client.readBytes(incoming.signature, sizeof(incoming.signature));
        if(iBytes != sizeof(outgoing.signature) || memcmp(outgoing.signature, incoming.signature, 10)) {
            LOG_ERROR("Incompatible ZMTP signature");
            return {};
        }
        LOG_DEBUG("Verified ZMTP signature match");

        // Send and read versions - only compare major version
        new_client.write(outgoing.version, sizeof(outgoing.version));
        iBytes = new_client.readBytes(incoming.version, sizeof(incoming.version));
        if(iBytes != sizeof(outgoing.version) || outgoing.version[0] != incoming.version[0]) {
            LOG_ERROR("Incompatible ZMTP version received:", incoming.version[0]);
            return {};
        }
        LOG_DEBUG("Verified ZMTP version match");

        // Send and receive the remainder of the greeting
        new_client.write(outgoing.mechanism, sizeof(outgoing.mechanism));
        new_client.write(outgoing.as_server, sizeof(outgoing.as_server));
        new_client.write(outgoing.filler, sizeof(outgoing.filler));
        new_client.readBytes(incoming.mechanism, sizeof(incoming.mechanism));
        new_client.readBytes(incoming.as_server, sizeof(incoming.as_server));
        new_client.readBytes(incoming.filler, sizeof(incoming.filler));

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
        zmtp_send(&new_client, &handshake);

        // Read handshake from subscriber
        zmtp_recv(&new_client, &handshake);
        print_msg(&handshake);
        // Incoming message content:
        // command size (5) and command ("READY")
        // property size (11) and property ("Socket-Type")
        // filler (3x 0), value size (3) and value (e.g. "PUB")
        // property size (8) and property ("Identity")
        // filler (4x 0)

        if(handshake.size >= 25 && verify_incoming_socket_type(handshake.data + 22)) {
            LOG_DEBUG("Verified that remote peer has correct socket type, accepting.");
            return new_client;
        }
    }
    return {};
}

bool ZMTPSocket::verify_incoming_socket_type(char* data) {
    if(socket_in_ == Type::PUB) {
        return (data[0] == 'P' && data[1] == 'U' && data[2] == 'B');
    } else if(socket_in_ == Type::SUB) {
        return (data[0] == 'S' && data[1] == 'U' && data[2] == 'B');
    } else if(socket_in_ == Type::REQ) {
        return (data[0] == 'R' && data[1] == 'E' && data[2] == 'Q');
    } else if(socket_in_ == Type::REP) {
        return (data[0] == 'R' && data[1] == 'E' && data[2] == 'P');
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

void ZMTPSocket::zmtp_recv(ZClient* client, zmtp_msg_t* msg) {
    client->readBytes((byte*)msg, 2);
    client->readBytes(msg->data, msg->size);
}

void ZMTPSocket::zmtp_send(ZClient* client, zmtp_msg_t* msg) {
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
        LOG_DEBUG(line);
    }
}

void ZMTPSocket::print_msg(zmtp_msg_t* msg) {
    print_bytes(msg->size, msg->data);
}
