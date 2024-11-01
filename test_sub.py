#!/usr/bin/env python3
"""
SPDX-FileCopyrightText: 2024 DESY and the Constellation authors
SPDX-License-Identifier: EUPL-1.2

Testing script for MicroSat CMDP messages
"""

import argparse
import sys

import msgpack
import zmq

if __name__ == "__main__":
    # Parse optional port
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", nargs="?", default=49152)
    parser.add_argument("--ip", type=str, nargs="?", default="127.0.0.1")
    parser.add_argument("--level", type=str, nargs="*", default="LOG")
    options = parser.parse_args()

    # Prepare our context and subscriber
    context = zmq.Context()
    subscriber = zmq.Socket(context, zmq.SUB)
    subscriber.connect(f"tcp://{options.ip}:{options.port}")

    # Subscribe to all LOG message
    for lvl in options.level:
        subscriber.setsockopt_string(zmq.SUBSCRIBE, lvl)

    print(f"Starting to listen to {options.port}")
    while True:
        # We except three frames
        recv_msgs = subscriber.recv_multipart()
        if len(recv_msgs) != 3:
            print("Failed receiving message")
            sys.exit(1)
        # Read topic
        topic = recv_msgs[0].decode("utf-8")
        # Read header
        unpacker_header = msgpack.Unpacker()
        unpacker_header.feed(recv_msgs[1])
        protocol = unpacker_header.unpack()
        sender = unpacker_header.unpack()
        time = unpacker_header.unpack()
        tags = unpacker_header.unpack()
        # Read payload
        msg = recv_msgs[2].decode("utf-8")
        # Print message
        print(f"\nGot message with topic {topic}")
        print(f"Header:  {protocol[:4]}{ord(protocol[4])}")
        print(f"Sender:  {sender}")
        print(f"Time:    {time.to_datetime()}")
        print(f"Tags:    {tags}")
        print(f"Message: {msg}")
