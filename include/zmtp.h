//  This is the 3.0 greeting (64 bytes)
typedef struct {
    byte signature [10];
    byte version [2];
    byte mechanism [20];
    byte as_server [1];
    byte filler [31];
} zmtp_greeting_t;

//  ZMTP 2.0 or 3.0 short frame
typedef struct {
    byte flags;             //  Must be zero
    byte size;              //  Size, 0 to 255 bytes
    char data [255];        //  Message data
} zmtp_msg_t;

//  This is our greeting (64 octets)
zmtp_greeting_t outgoing = {
    { 0xFF, 0, 0, 0, 0, 0, 0, 0, 1, 0x7F },
    { 3, 0 },
    { 'N', 'U', 'L', 'L', 0 },
    { 0 },
    { 0 }
};

static void zmtp_recv(WiFiClient* client, zmtp_msg_t *msg) {
    client->readBytes((byte *)msg, 2);
    client->readBytes(msg->data, msg->size);
}

static void zmtp_send(WiFiClient* client, zmtp_msg_t *msg) {
    client->write((byte *)msg, msg->size + 2);
    client->flush();
}
