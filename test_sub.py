#!/usr/bin/python
import sys
import zmq
import time
import msgpack

port = "5556"
topic = "LOG/"

if len(sys.argv) > 1:
    port =  sys.argv[1]
    int(port)

if len(sys.argv) > 2:
    topic =  sys.argv[2]
    
# Socket to talk to server
context = zmq.Context()
socket = context.socket(zmq.SUB)

print ("Subscribe...")

socket.connect ("tcp://192.168.179.12:%s" % port)
socket.setsockopt_string(zmq.SUBSCRIBE, topic)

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
    payload = recv_msgs[2].decode('utf-8')

    print(f'\nGot message with topic {topic}')
    print(f'Header:  {protocol[:4]}{ord(protocol[4])}')
    print(f'Sender:  {sender}')
    print(f'Time:    {time.to_datetime()}')
    print(f'Tags:    {tags}')
    print(f'Payload: {payload}')

