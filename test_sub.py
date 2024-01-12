#!/usr/bin/python
import sys
import zmq
import time
import msgpack
import signal
import sys


ip = "192.168.179.12"
port = "5556"
topic = "LOG/"

if len(sys.argv) > 1:
    ip = sys.argv[1]

if len(sys.argv) > 2:
    port =  sys.argv[2]
    int(port)

if len(sys.argv) > 3:
    topic =  sys.argv[3]
    
# Socket to talk to server
context = zmq.Context()
socket = context.socket(zmq.SUB)

def signal_handler(sig, frame):
    print('Disconnecting!')
    socket.close();
    sys.exit(0)

signal.signal(signal.SIGINT, signal_handler)

print ("Subscribe...")
socket.setsockopt_string(zmq.SUBSCRIBE, topic)

socket.connect("tcp://%s:%s" % (ip, port))

print ("Subscribed!")

while True:
    recv_msgs = socket.recv_multipart()
    if len(recv_msgs) != 3:
        print('Failed receiving message')
        sys.exit(1)

    topic = recv_msgs[0].decode('utf-8')
    unpacker = msgpack.Unpacker()
    unpacker.feed(recv_msgs[1])
    protocol = unpacker.unpack()
    sender = unpacker.unpack()
    time = unpacker.unpack()
    tags = unpacker.unpack()
    unpacker.feed(recv_msgs[2])
    payload = unpacker.unpack()

    print(f'\nGot message with topic {topic}')
    print(f'Header:  {protocol[:4]}{ord(protocol[4])}')
    print(f'Sender:  {sender}')
    print(f'Time:    {time.to_datetime()}')
    print(f'Tags:    {tags}')
    print(f'Payload: {payload}')

