#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <atomic>
#include <thread>
#include <string>
#include <stdexcept>
#include <algorithm>
#include <vector>
#include <cstdint>
#include <cctype>
#include <utility>

// Deterministic loopback server for BITS. No external network or software.
class HttpServer final
{
public:
    explicit HttpServer(std::size_t bytes = 1024 * 1024, DWORD delay = 0)
        : HttpServer(Generate(bytes), delay) {}
    explicit HttpServer(std::vector<char> bytes, DWORD delay = 0)
        : payload(std::move(bytes)), delay(delay)
    {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data))
            throw std::runtime_error("WSAStartup");
        listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (listener == INVALID_SOCKET ||
            bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ||
            listen(listener, SOMAXCONN))
            throw std::runtime_error("HTTP listen");
        int size = sizeof(address);
        if (getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size))
            throw std::runtime_error("getsockname");
        port = ntohs(address.sin_port);
        thread = std::thread([this] { Run(); });
    }

    ~HttpServer()
    {
        stopping = true;
        closesocket(listener);
        if (thread.joinable())
            thread.join();
        for (std::thread& client : clients) if (client.joinable()) client.join();
        WSACleanup();
    }

    std::wstring Url(const wchar_t* path = L"/payload.bin") const
    {
        return L"http://127.0.0.1:" + std::to_wstring(port) + path;
    }

    const std::vector<char>& Payload() const { return payload; }
    std::atomic<unsigned> heads{0}, gets{0}, ranges{0}, activeGets{0}, peakGets{0}, interruptions{0};

private:
    static std::vector<char> Generate(std::size_t bytes)
    {
        std::vector<char> result(bytes);
        for (std::size_t i = 0; i < bytes; ++i)
            result[i] = static_cast<char>((i * 31 + 17) % 251);
        return result;
    }

    static bool Send(SOCKET client, const char* bytes, std::size_t length)
    {
        while (length)
        {
            const int sent = send(client, bytes, static_cast<int>((std::min)(length, std::size_t{65536})), 0);
            if (sent <= 0)
                return false;
            bytes += sent;
            length -= sent;
        }
        return true;
    }

    void Run()
    {
        while (!stopping)
        {
            SOCKET client = accept(listener, nullptr, nullptr);
            if (client == INVALID_SOCKET)
                break;
            DWORD timeout = 2000;
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            clients.emplace_back([this, client] {
                try { Serve(client); } catch (...) {}
                closesocket(client);
            });
        }
    }

    void Serve(SOCKET client)
    {
        std::string request;
        char buffer[4096];
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 65536)
        {
            const int received = recv(client, buffer, sizeof(buffer), 0);
            if (received <= 0)
                return;
            request.append(buffer, received);
        }
        const bool head = request.starts_with("HEAD ");
        const bool dynamic = request.find(" /dynamic ") != std::string::npos;
        const bool noRange = request.find(" /no-range ") != std::string::npos;
        const bool interrupt = request.find(" /interrupt ") != std::string::npos;
        if (head) ++heads; else ++gets;
        if (request.find(" /redirect ") != std::string::npos)
        {
            const std::string response = "HTTP/1.1 302 Found\r\nLocation: /payload.bin\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            Send(client, response.data(), response.size());
            return;
        }
        if (request.find(" /missing ") != std::string::npos)
        {
            const std::string response = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            Send(client, response.data(), response.size());
            return;
        }
        std::string lower = request;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(tolower(c)); });
        if (request.find(" /auth ") != std::string::npos &&
            lower.find("\r\nauthorization: bearer atomdl-fixture\r\n") == std::string::npos)
        {
            const std::string response = "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Bearer\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            Send(client, response.data(), response.size());
            return;
        }
        if (request.starts_with("POST ") && request.find(" /echo ") != std::string::npos)
        {
            const std::size_t field = lower.find("\r\ncontent-length:");
            if (field == std::string::npos) return;
            const std::size_t length = std::stoull(lower.substr(field + 17));
            if (length > 1024 * 1024) return;
            const std::size_t offset = request.find("\r\n\r\n") + 4;
            while (request.size() - offset < length)
            {
                const int received = recv(client, buffer, sizeof(buffer), 0);
                if (received <= 0) return;
                request.append(buffer, received);
            }
            const std::string response = "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(length) + "\r\nConnection: close\r\n\r\n";
            if (Send(client, response.data(), response.size())) Send(client, request.data() + offset, length);
            return;
        }
        std::size_t first = 0, last = payload.size() - 1;
        const std::size_t range = lower.find("\r\nrange: bytes=");
        const bool partial = range != std::string::npos && !noRange && !dynamic;
        if (partial)
        {
            ++ranges;
            const std::size_t start = range + 15;
            const std::size_t dash = lower.find('-', start);
            first = std::stoull(lower.substr(start, dash - start));
            const std::size_t end = lower.find("\r\n", dash);
            if (end > dash + 1)
                last = (std::min)(last, static_cast<std::size_t>(std::stoull(lower.substr(dash + 1, end - dash - 1))));
        }
        if (first > last || first >= payload.size())
        {
            const std::string response = "HTTP/1.1 416 Range Not Satisfiable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            Send(client, response.data(), response.size());
            return;
        }
        std::string response = partial ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n";
        response += "Content-Type: application/octet-stream\r\nAccept-Ranges: bytes\r\n"
            "Last-Modified: Wed, 01 Jan 2020 00:00:00 GMT\r\nETag: \"atomdl-fixture\"\r\n"
            "Connection: close\r\n";
        if (!dynamic) response += "Content-Length: " + std::to_string(last - first + 1) + "\r\n";
        if (partial)
            response += "Content-Range: bytes " + std::to_string(first) + "-" + std::to_string(last) + "/" + std::to_string(payload.size()) + "\r\n";
        response += "\r\n";
        if (!Send(client, response.data(), response.size()) || head)
            return;
        const unsigned active = ++activeGets;
        unsigned peak = peakGets.load();
        while (active > peak && !peakGets.compare_exchange_weak(peak, active)) {}
        for (std::size_t offset = first; offset <= last && !stopping;)
        {
            const std::size_t count = (std::min)(std::size_t{65536}, last - offset + 1);
            if (!Send(client, payload.data() + offset, count))
                break;
            offset += count;
            if (interrupt && offset - first >= 1024 * 1024 && interruptions.exchange(1) == 0)
                break;
            if (delay) Sleep(delay);
        }
        --activeGets;
    }

    std::vector<char> payload;
    DWORD delay;
    SOCKET listener = INVALID_SOCKET;
    unsigned short port = 0;
    std::atomic<bool> stopping{false};
    std::thread thread;
    std::vector<std::thread> clients;
};
