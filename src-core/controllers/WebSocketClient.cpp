/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "WebSocketClient.h"
#include "utils/string_utils.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <spdlog/fmt/fmt.h>
#include <thread>

#include <log.h>

WebSocketClient::WebSocketClient()
{
    _connected = false;
}

bool WebSocketClient::Connect(std::string ip, std::string url)
{
    spdlog::debug("Connecting to websocket {} {}.", UrlForLog(ip), url);

    if (!_socket.Connect(ip, _port, "", false)) {
        spdlog::error("    Failed to connect.");
        return false;
    }
    // Without this a controller that never answers blocks the reads below, and Receive(), forever.
    _socket.SetReadTimeoutMs(_messageTimeoutMs);

    _connected = true;

    spdlog::debug("    Connected.");

    if (url == "") url = "/";
    const std::string line = fmt::format("GET {} HTTP/1.1\r\nHost: {}\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Key: x3JJHMbDL1EzLkh9GBhXDw==\r\nSec-WebSocket-Version: 13\r\nOrigin:http://{}/\r\n\r\n", url, ip, ip);
    _socket.Write(reinterpret_cast<const uint8_t*>(line.c_str()), line.size());
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    const std::string answer = ReadSocket();
    int status = 0;
    if (answer.rfind("HTTP/1.1 ", 0) == 0 && answer.size() >= 12) {
        status = static_cast<int>(std::strtol(answer.substr(9, 3).c_str(), nullptr, 10));
    }

    if (status == 101) {
        spdlog::debug("    Converted to websocket.");

        ClearIncomingData();

        return true;
    }

    spdlog::error("     Failed to convert to web socket {}.", status);

    _socket.Close();
    _connected = false;

    return false;
}

bool WebSocketClient::Send(std::string message)
{
    
    spdlog::debug("WebSocket Sent: {}", message);
    //printf("Send: %s\n", message.c_str());

    bool useMask = false;
    const uint8_t masking_key[4] = { 0x12, 0x34, 0x56, 0x78 };
    std::vector<uint8_t> header;
    header.assign(2 + (message.size() >= 126 ? 2 : 0) + (message.size() >= 65536 ? 6 : 0) + (useMask ? 4 : 0), 0);
    header[0] = 0x80 | 0x01;
    if (false) {}
    else if (message.size() < 126) {
        header[1] = (message.size() & 0xff) | (useMask ? 0x80 : 0);
        if (useMask) {
            header[2] = masking_key[0];
            header[3] = masking_key[1];
            header[4] = masking_key[2];
            header[5] = masking_key[3];
        }
    } else if (message.size() < 65536) {
        header[1] = 126 | (useMask ? 0x80 : 0);
        header[2] = (message.size() >> 8) & 0xff;
        header[3] = (message.size() >> 0) & 0xff;
        if (useMask) {
            header[4] = masking_key[0];
            header[5] = masking_key[1];
            header[6] = masking_key[2];
            header[7] = masking_key[3];
        }
    } else { // TODO: run coverage testing here
        header[1] = 127 | (useMask ? 0x80 : 0);
        header[2] = 0; // (message.size() >> 56) & 0xff;
        header[3] = 0; // (message.size() >> 48) & 0xff;
        header[4] = 0; // (message.size() >> 40) & 0xff;
        header[5] = 0; // (message.size() >> 32) & 0xff;
        header[6] = (message.size() >> 24) & 0xff;
        header[7] = (message.size() >> 16) & 0xff;
        header[8] = (message.size() >> 8) & 0xff;
        header[9] = (message.size() >> 0) & 0xff;
        if (useMask) {
            header[10] = masking_key[0];
            header[11] = masking_key[1];
            header[12] = masking_key[2];
            header[13] = masking_key[3];
        }
    }
    for (size_t i = 0; i < message.size(); i++) {
        header.push_back(message[i]);
    }
    return _socket.Write(&header[0], header.size());
}

bool WebSocketClient::ReadExactly(uint8_t* data, size_t length, std::chrono::steady_clock::time_point deadline)
{
    size_t total = 0;
    while (total < length) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) {
            return false;
        }
        errno = 0;
        if (!_socket.WaitForData(static_cast<int>(remaining))) {
            if (errno == EINTR) {
                continue; // a signal cut the wait short
            }
            return false;
        }
        const int read = _socket.Read(data + total, length - total);
        if (read <= 0) {
            return false;
        }
        total += static_cast<size_t>(read);
    }
    return true;
}

// Part of a message has been read, so the rest of the stream can no longer be understood.
std::string WebSocketClient::DropConnection(const char* reason)
{
    spdlog::error("WebSocket closed: {}.", reason);
    _socket.Close();
    _connected = false;
    return "";
}

std::string WebSocketClient::Receive()
{
    // The controllers answer with a few KB of JSON. The limit only stops a bad length from using up the memory.
    constexpr uint64_t MAX_MESSAGE_SIZE = 1024 * 1024;

    uint8_t buffer[8192];
    if (_socket.Peek(buffer, 1) < 1) {
        return "";
    }

    // Once a message has started, all of it has to arrive in this time.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(_messageTimeoutMs);

    std::string res;
    uint64_t received = 0;
    bool started = false;
    bool complete = false;
    while (!complete) {
        uint8_t header[2];
        if (!ReadExactly(header, sizeof(header), deadline)) {
            return DropConnection("incomplete frame header");
        }
        const bool fin = (header[0] & 0x80) == 0x80;
        const uint8_t opcode = header[0] & 0x0f;
        const bool mask = (header[1] & 0x80) == 0x80;

        uint64_t N = header[1] & 0x7f;
        if (N >= 126) {
            uint8_t extended[8];
            const size_t count = N == 126 ? 2 : 8;
            if (!ReadExactly(extended, count, deadline)) {
                return DropConnection("incomplete frame header");
            }
            N = 0;
            for (size_t i = 0; i < count; ++i) {
                N = (N << 8) | extended[i];
            }
        }

        uint8_t masking_key[4] = { 0, 0, 0, 0 };
        if (mask && !ReadExactly(masking_key, sizeof(masking_key), deadline)) {
            return DropConnection("incomplete frame header");
        }

        // received never exceeds the limit, so this can not wrap whatever length the frame claims
        if (N > MAX_MESSAGE_SIZE - received) {
            return DropConnection("message too large");
        }
        received += N;

        std::string payload;
        while (payload.size() < N) {
            const size_t count = static_cast<size_t>(std::min<uint64_t>(sizeof(buffer), N - payload.size()));
            if (!ReadExactly(buffer, count, deadline)) {
                return DropConnection("incomplete frame");
            }
            for (size_t j = 0; j < count; ++j) {
                payload.push_back(static_cast<char>(buffer[j] ^ masking_key[payload.size() & 0x3]));
            }
        }

        // Control frames can come between the frames of a message and are no part of it.
        if (opcode >= 0x8) {
            if (opcode == 0x8) {
                return DropConnection("closed by the controller");
            }
            if (opcode == 0x9 && payload.size() < 126) {
                std::string pong{ static_cast<char>(0x8A), static_cast<char>(payload.size()) };
                pong += payload;
                _socket.Write(reinterpret_cast<const uint8_t*>(pong.data()), pong.size());
            }
            if (!started) {
                return "";
            }
            continue;
        }

        started = true;
        complete = fin;
        // the text of a frame ends at its first zero byte, if it has one
        res += payload.c_str();
    }
    spdlog::debug("WebSocket Received: {}", res);
    return res;
}

std::string WebSocketClient::ReadSocket()
{
    unsigned char buffer[4096];
    memset(buffer, 0x00, sizeof(buffer));
    for (int i = 0; i < 2 || (i < 255 && buffer[i - 2] != '\r' && buffer[i - 1] != '\n'); ++i) {
        _socket.Read(&buffer[i], 1);
        if (_socket.LastReadCount() == 0) return "";
        buffer[i+1] = 0;
    }

    return std::string((char*)buffer);
}

void WebSocketClient::ClearIncomingData()
{
    int to = _socket.GetReadTimeoutMs();
    _socket.SetReadTimeoutMs(1000);
    unsigned char buffer[4096];
    int read = 999;
    while (read != 0) {
        _socket.Read(buffer, sizeof(buffer));
        read = _socket.LastReadCount();
    }
    _socket.SetReadTimeoutMs(to);
}

WebSocketClient::~WebSocketClient()
{
    _socket.Close();
    _connected = false;
}
