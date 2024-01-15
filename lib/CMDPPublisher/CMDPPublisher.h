#pragma once

#include <array>
#include <set>
#include <stdint.h>
#include <string>

#include "Arduino.h"
#include <ArduinoWiFiServer.h>
#include <NTPClient.h>

#define CMDP_IDENTIFIER "CMDP\x01"

class CMDPPublisher {
    public:
        enum class Level : int {
            TRACE = 0,
            DEBUG = 1,
            INFO = 2,
            WARNING = 3,
            STATUS = 4,
            CRITICAL = 5,
            OFF = 6,
        };


        /**
         * \brief Return singleton instance of the logger
         * \return Logger instance
         */
        static CMDPPublisher& getInstance() {
            return getInstanceImpl();
        }

        /**
         * \brief Initialize the singleton logger instance
         *
         * \param host_name Name of the CMDP host
         * \param port Port to bind to
         * \param ntp_client Optional pointer to a NTPClient to allow sending the local time.
         */
        static void init(const std::string& host_name, uint16_t port, NTPClient* ntp_client);

        CMDPPublisher(CMDPPublisher const&) = delete;
        void operator=(CMDPPublisher const&) = delete;

        /**
         * \brief Start the CMDP publisher
         * \details This method should be called in the setup() function of the main program.
         * \return Boolean indicating the success of the operation
         */
        static bool begin();

        /**
         * \brief Updating of the CMDP publisher
         * \details This method handles all connections and incoming messages and therefore needs to be called in every
         * iteration of the main program loop() function. It will register new clients and perform the ZMTP 3.0 handshake
         * with them, it will listen to incoming subscription messages from clients and update the subscription database
         * accordingly, and it will close orphaned client connection after disconnect and clear their subscriptions.
         *
         * \return Boolean indicating the success of the operation
         */
        static bool update();

        /**
         * \brief Send a log message via CMDP to all connected and subscribed peers
         * \details This method takes a string, assembles a full CMDPv1-compliant log message consisting of three frames
         * (topic, header, payload) and sends it to all connected peers which have a corresponding topic subscription.
         *
         * Clients without subscription are skipped, i.e. the messages are not sent over the network.
         *
         * The topic is assembled from the string "LOG/" and the provided log level. The log level should be provided in
         * upper-case characters and shall consist of one of the logging levels defined by the CMDP protocol.
         *
         * The MsgPack library is used to pack the header frame of the CMDP messages.
         *
         * \param level String setting the log level
         * \param file The file name of the file containing the log message
         * \param function The function containing the log message
         * \param line The line number of the log message
         * \param name Name of the logger, added to the topic string
         * \param logmsg Log message to be sent as payload
         */
        void log(const Level level,
                 const std::string& file,
                 const __FlashStringHelper* function,
                 uint32_t line,
                 const std::string& name,
                 const std::string& logmsg);

        /**
         * \brief Send a log message via CMDP to all connected and subscribed peers
         *
         * \param level String setting the log level
         * \param file The file name of the file containing the log message
         * \param function The function containing the log message
         * \param line The line number of the log message
         * \param logmsg Log message to be sent as payload
         */
        void log(const Level level,
                 const std::string& file,
                 const __FlashStringHelper* function,
                 uint32_t line,
                 const std::string& logmsg);

        static Level getCurrentLevel() { return getInstance().lowest_subscription_level_; }

    private:

        static CMDPPublisher& getInstanceImpl(const std::string& host_name = "", uint16_t port = 0, NTPClient* ntp_client = nullptr);

        /**
         * \brief Constructor for a CMDPv1 publisher
         * \details This class allow to publish CMDPv1 messages and receive topic subscriptions from multiple clients.
         * A NTPClient pointer can be passed to allow sending of timestamps, if none is present, the time since start-up of
         * the device will be sent.
         *
         * \param host_name Name of the CMDP host
         * \param port Port to bind to
         * \param ntp_client Optional pointer to a NTPClient to allow sending the local time.
         */
        CMDPPublisher(const std::string& host_name = "", uint16_t port = 0, NTPClient* ntp_client = nullptr);

        //  ZMTP 3.0 greeting (64 bytes)
        typedef struct {
            byte signature [10];
            byte version [2];
            byte mechanism [20];
            byte as_server [1];
            byte filler [31];
        } zmtp_greeting_t;

        //  ZMTP 2.0 or 3.0 short frame
        typedef struct {
            byte flags;
            byte size;
            char data [255];
        } zmtp_msg_t;

        // Register new clients and perform handshake
        void handle_connect();
        // Handle all incoming messages from clients (subscriptions, unsubscription, ...)
        void handle_messages();
        // Clean up after client disconnect, clear subscriptions
        void handle_disconnect();

        // Update the global logging level from the lowest subscription level we have
        void update_logging_level();

        // Helper to receive ZMQ messages. First reads the message length and then accordingly many bytes
        static void zmtp_recv(WiFiClient* client, zmtp_msg_t *msg);
        // Helper to send ZMQ messages
        static void zmtp_send(WiFiClient* client, zmtp_msg_t *msg);

        // Print bytes from buffer verbatim
        static void print_bytes(int bytes, char* buf);
        // Print content of ZMQ message as bytes verbatim
        static void print_msg(zmtp_msg_t* msg);

        std::string get_level_identifier(Level lvl);

        // Host name of this CMDP publisher
        std::string host_name_{};

        // Server listening to incoming subscriptions
        ArduinoWiFiServer publisher_;

        // List of clients for opened connections
        std::array<WiFiClient, 8> clients_;
        std::array<bool, 8> clients_active_;
        std::array<std::set<std::string>, 8> subscriptions_;
        Level lowest_subscription_level_{Level::OFF};

        // NTP Client pointer
        NTPClient* time_client_;
};

#ifndef __FILE_NAME__
/**
 *  @brief Base name of the file without the directory
 */
#define __FILE_NAME__ (strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__)
#endif

#define CMDPLOG(level, ...)                                                                                                 \
    if(CMDPPublisher::Level::level >= CMDPPublisher::getCurrentLevel())                                                     \
    CMDPPublisher::getInstance().log(CMDPPublisher::Level::level, __FILE_NAME__, FPSTR(__func__), __LINE__, __VA_ARGS__)

// Some comment on __func__: this resides on flash storage, so we need to access it using FPSTR(). Copying it to string is
// cumbersome, so passing through the pointer and creating the final object directly from the __FlashStringHelper pointer.
