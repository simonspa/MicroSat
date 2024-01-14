#pragma once

 #include <stdint.h>

#include <Udp.h>

/**
 * \class CHIRPManager
 * \brief Minimalist implementation of a CHIRP client
 *
 * \details This class implements a CHIRP client which can be used to send OFFER and DEPART beacons and react to REQUEST
 * beacons. It currently does *not* allow to send REQUEST beacons or react to DEPART beacons. This means the implementation
 * is limited to offering services but not consuming or discovering other services.
 */
class CHIRPManager {
    public:
        /** CHIRP message type */
        enum class MessageType : uint8_t {
            /** A message with REQUEST type indicates that CHIRP hosts should reply with an OFFER */
            REQUEST = '\x01',

            /** A message with OFFER type indicates that service is available */
            OFFER = '\x02',

            /** A message with DEPART type indicates that a service is no longer available */
            DEPART = '\x03',
        };

        /** CHIRP service identifier */
        enum class ServiceIdentifier : uint8_t {
            /** The CONTROL service identifier indicates a CSCP (Constellation Satellite Control Protocol) service */
            CONTROL = '\x01',

            /** The HEARTBEAT service identifier indicates a CHBP (Constellation Heartbeat Broadcasting Protocol) service */
            HEARTBEAT = '\x02',

            /** The MONITORING service identifier indicates a CMDP (Constellation Monitoring Distribution Protocol) service */
            MONITORING = '\x03',

            /** The DATA service identifier indicates a CDTP (Constellation Data Transmission Protocol) service */
            DATA = '\x04',
        };

        /** A service offered by the host and announced by the :cpp:class:`Manager` */
        struct RegisteredService {
            /** Service identifier of the offered service */
            ServiceIdentifier identifier;

            /** Port of the offered service */
            uint16_t port;

            bool operator<(const RegisteredService& other) const;
        };


        /**
         * \brief Return singleton instance of the CHIRP manager
         * \return CHIRP manager instance
         */
        static CHIRPManager& getInstance() {
            return getInstanceImpl();
        }

        /**
         * \brief Initialize the singleton CHIRP manager instance
         *
         * \param udpclient Pointer to the UDP client to use for CHIRPing
         */
        static void init(UDP* udpclient);

        CHIRPManager(CHIRPManager const&) = delete;
        void operator=(CHIRPManager const&) = delete;

        /**
         * \brief Start the CHIRP manager
         * \details This method should be called in the setup() function of the main program.
         *
         * \param port UDP port to listen on
         * \return Boolean indicating the success of the operation
         */
        static bool begin(uint16_t port);

        /**
         * \brief Updating of the CHIRP manager
         * \details This method handles all outgoing and incoming CHIRP messages and therefore needs to be called in every
         * iteration of the main program loop() function.
         *
         * \return Boolean indicating the success of the operation
         */
        static bool update();

        /**
         * \brief Register a service offered by the host in the manager
         *
         * \details Calling this function sends a CHIRP broadcast with OFFER type, and registers the service such that the
         * manager responds to CHIRP broadcasts with REQUEST type and the corresponding service identifier.
         *
         * \param service_id Service identifier of the offered service
         * \param port Port of the offered service
         * \retval true if the service was registered
         * \retval false if the service was already registered
         */
        bool RegisterService(ServiceIdentifier service_id, uint16_t port);

        /**
         * \brief Unregister a previously registered service offered by the host in the manager
         *
         * \details Calling this function sends a CHIRP broadcast with DEPART type and removes the service from manager.
         *
         * \param service_id Service identifier of the previously offered service
         * \param port Port of the previously offered service
         * \retval true If the service was unregistered
         * \retval false If the service was never registered
         */
        bool UnregisterService(ServiceIdentifier service_id, uint16_t port);

        /**
         * \brief Unregisters all offered services registered in the manager
         *
         * \details Equivalent to calling `UnregisterService` for every registered service.
         */
        void UnregisterServices();

    private:

        static CHIRPManager& getInstanceImpl(UDP* udpclient = nullptr);

        /**
         * \brief Constructor for a CHIRP manager
         *
         * \param port Port to bind to
         */
        CHIRPManager(UDP* udpclient = nullptr);

        /**
         * \brief Send a CHIRP broadcast
         *
         * \param type CHIRP broadcast message type
         * \param service Service with identifier and port
         */
        void send_message(MessageType type, RegisteredService service);

        /**
         * \brief Receive and process a CHIRP broadcast
         *
         * \details This method will process received CHIRP broadcast messages such as REQUESTs and respond with appropriate
         * CHIRP messages
         */
        void receive_messages();

        // Mark manager as initialized
        bool initialized_{false};

        UDP* udpclient_{nullptr};

};