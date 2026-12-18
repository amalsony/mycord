# MyCord

MyCord is a C++17 terminal chat client that uses the TCP protocol

## Run locally

Requires a C++17 compiler, `make`, and Python 3 on macOS or Linux.

Build the client and start the server in one terminal.

```sh
make
python3 server.py 8080
```

In a second terminal, join as `alice`.

```sh
USER=alice ./client --port 8080
```

Type a message and press Enter to send it. To test a conversation, start another client with `USER=bob`.

## Credit

This project is adapeted from my systems programming course at Penn State (CMPSC 311). Dr. Alexandar Devic created the original MyCord systems programming project and the Python server (`server.py`) included in this repository.
