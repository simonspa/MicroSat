/**
 * @file
 * @brief Minimalist ZMTP Socket implementation, lacking many ZMQ features
 *
 * @copyright Copyright (c) 2024 DESY and the Constellation authors.
 * This software is distributed under the terms of the EUPL-1.2 License, copied verbatim in the file "LICENSE.md".
 * SPDX-License-Identifier: EUPL-1.2
 */

#pragma once

#include "ZMTPClient.h"

#include <machine/endian.h>

#if _BYTE_ORDER == _LITTLE_ENDIAN
#define htonll(_x) __bswap64(_x)
#define ntohll(_x) __bswap64(_x)
#else
#define htonll(_x) ((__uint64_t)(_x))
#define ntohll(_x) ((__uint64_t)(_x))
#endif

class ZMTPSocket {
public:
    enum class Type {
        PUB,
        SUB,
        REQ,
        REP
    };

    /**
     * \brief Return port used for this listener socket
     * \return Port this socket binds to
     */
    uint16_t getPort() { return port_; }

protected:
    //  ZMTP Frame
    // Flags are: SNDMORE (bit 0), LONG (bit 1) and COMMAND (bit 2), the rest must be zero
    class ZMTPFrame {
    public:
        enum class Flags : uint8_t {
            SNDMORE = 0x1,
            LONG = 0x2,
            COMMAND = 0x4,
        };

        ZMTPFrame(byte f, size_t s, const char* ptr) : flags(f), size(s), data((char*)ptr), greedy(!ptr) {
            // Set correct size flag:
            if(size > 255) {
                flags |= (uint8_t)Flags::LONG;
            }
        }

        ZMTPFrame(byte f, size_t s = 0) : flags(f), size(s) {
            // Set correct size flag:
            if(size > 255) {
                flags |= (uint8_t)Flags::LONG;
            }
            // if we have non-zero size, let's allocate memory:
            if(size > 0) {
                greedy = true;
                data = (char*)malloc(sizeof(char) * size);
            }
        }

        ZMTPFrame() = default;

        ~ZMTPFrame() {
            if(greedy) {
                free(data);
            }
        }

        void recv(ZMTPClient* client);
        void send(ZMTPClient* client);

        byte flags {0};
        size_t size {0};
        char* data {nullptr};
        bool greedy {false};
    };

    /**
     * \brief Constructor which takes a defined port to listen for messages on
     *
     * \param port Port to listen on for incoming ZMTP3 messages
     */
    explicit ZMTPSocket(Type incoming, Type outgoing, uint16_t port)
        : socket_in_(incoming), socket_out_(outgoing), port_(port), publisher_(port) {};

    /**
     * \brief Constructor which automatically assigns an ephemeral port to the socket according to the range defined by IANA
     */
    ZMTPSocket(Type incoming, Type outgoing)
        : socket_in_(incoming), socket_out_(outgoing), port_(random(49152, 65535)), publisher_(port_) {};

    bool begin();

    ZMTPClient query_clients();

    bool perform_handshake(ZMTPClient* client);

    // Print bytes from buffer verbatim
    static void print_bytes(int bytes, const char* buf);
    // Print content of ZMQ message as bytes verbatim
    static void print_msg(ZMTPFrame* msg);

private:
    //  ZMTP 3.0 greeting (64 bytes)
    typedef struct {
        byte signature[10];
        byte version[2];
        byte mechanism[20];
        byte as_server[1];
        byte filler[31];
    } zmtp_greeting_t;

    /**
     * \brief Helper to inject correct socket type identifier into handshake data
     * \param data Pointer to handshake data
     */
    void append_outgoing_socket_type(void* data);

    /**
     * \brief Helper to verify correct socket type identifier in received handshake data
     * \param data Pointer to received handshake data
     * \param length Number of characters available for comparison
     */
    bool verify_incoming_socket_type(char* data, size_t length);

    // Types of ports:
    Type socket_in_;
    Type socket_out_;

    // Server listening to incoming subscriptions
    uint16_t port_;
    ZServer publisher_;
};
