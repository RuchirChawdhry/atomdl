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
#include <mutex>
#include <sstream>
#include <iostream>
#include <syncstream>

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
    std::atomic<unsigned> heads{0}, gets{0}, ranges{0}, activeGets{0}, peakGets{0}, interruptions{0}, changes{0}, uploads{0}, accepted{0};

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
            ++accepted;
            DWORD timeout = 2000;
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            clients.emplace_back([this, client] {
                try { Serve(client); } catch (...) {}
                closesocket(client);
            });
        }
    }

    void KeepAlive(SOCKET client, std::string request)
    {
        char buffer[4096];
        while (!stopping)
        {
            const auto end = request.find("\r\n\r\n");
            if (end == std::string::npos)
            {
                const int received = recv(client, buffer, sizeof(buffer), 0);
                if (received <= 0) return;
                request.append(buffer, received);
                continue;
            }
            const std::string header = request.substr(0,end+4);
            request.erase(0,end+4);
            const bool head = header.starts_with("HEAD ");
            if (head) ++heads; else ++gets;
            const std::string response = "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(payload.size()) +
                "\r\nAccept-Ranges: bytes\r\nETag: \"atomdl-fixture\"\r\nLast-Modified: Wed, 01 Jan 2020 00:00:00 GMT\r\nConnection: keep-alive\r\n\r\n";
            if (!Send(client,response.data(),response.size()) || (!head && !Send(client,payload.data(),payload.size()))) return;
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
        if (request.find("/bits-upload") != std::string::npos || request.find("/bits-reply") != std::string::npos)
            std::osyncstream(std::cout) << "bits_fixture_request=" << request.substr(0,request.find("\r\n\r\n")) << std::endl;
        const bool head = request.starts_with("HEAD ");
        if (request.find(" /keepalive ") != std::string::npos) { KeepAlive(client, request); return; }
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
        const auto field = [&lower, &request](const std::string& key) {
            const auto begin = lower.find("\r\n" + key + ":");
            if (begin == std::string::npos) return std::string{};
            const auto value = request.find_first_not_of(" \t", begin + key.size() + 3);
            const auto end = request.find("\r\n", value);
            return request.substr(value, end - value);
        };
        if (request.starts_with("BITS_POST "))
        {
            std::string packet = field("bits-packet-type");
            std::transform(packet.begin(), packet.end(), packet.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
            const std::string session = "{a70d1000-1357-4321-9876-123456789abc}";
            std::osyncstream(std::cout) << "bits_upload_packet=" << packet << " header=" << request.substr(0,request.find("\r\n\r\n")) << std::endl;
            std::string response = "HTTP/1.1 200 OK\r\nBITS-Packet-Type: Ack\r\n";
            if (packet == "create-session")
            {
                const std::string offered = field("bits-supported-protocols");
                const auto first = offered.find('{');
                const auto last = offered.find('}', first);
                if (first == std::string::npos || last == std::string::npos) return;
                std::lock_guard lock(uploadMutex);
                uploaded.clear();
                response += "BITS-Protocol: " + offered.substr(first, last - first + 1) +
                    "\r\nBITS-Session-Id: " + session + "\r\nAccept-Encoding: Identity\r\n";
            }
            else if (packet == "fragment")
            {
                std::string receivedSession = field("bits-session-id");
                std::transform(receivedSession.begin(), receivedSession.end(), receivedSession.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
                if (receivedSession != session) return;
                const auto length = std::stoull(field("content-length"));
                if (length > 1024 * 1024) return;
                if (!field("expect").empty())
                {
                    const std::string interim = "HTTP/1.1 100 Continue\r\n\r\n";
                    if (!Send(client, interim.data(), interim.size())) return;
                }
                const auto offset = request.find("\r\n\r\n") + 4;
                while (request.size() - offset < length)
                {
                    const int received = recv(client, buffer, sizeof(buffer), 0);
                    if (received <= 0) return;
                    request.append(buffer, received);
                }
                const std::string contentRange = field("content-range");
                std::istringstream range(contentRange);
                std::string unit;
                std::uint64_t first = 0, last = 0, total = 0;
                char dash = 0, slash = 0;
                if (!(range >> unit >> first >> dash >> last >> slash >> total) || dash != '-' || slash != '/' ||
                    last < first || last - first + 1 != length || last >= total || total > 1024 * 1024) return;
                std::lock_guard lock(uploadMutex);
                if (first != uploaded.size()) return;
                uploaded.insert(uploaded.end(), request.begin() + offset, request.begin() + offset + static_cast<std::size_t>(length));
                response += "BITS-Session-Id: " + session + "\r\nBITS-Received-Content-Range: " + std::to_string(uploaded.size()) + "\r\n";
                if (uploaded.size() == total)
                {
                    ++uploads;
                    response += "BITS-Reply-URL: http://127.0.0.1:" + std::to_string(port) + "/bits-reply\r\n";
                }
            }
            else if (packet == "close-session" || packet == "cancel-session")
                response += "BITS-Session-Id: " + session + "\r\n";
            else if (packet != "ping") return;
            response += "Content-Length: 0\r\nConnection: close\r\n\r\n";
            Send(client, response.data(), response.size());
            return;
        }
        if (request.find(" /bits-reply ") != std::string::npos)
        {
            std::lock_guard lock(uploadMutex);
            const std::string response = "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(uploaded.size()) +
                "\r\nLast-Modified: Wed, 01 Jan 2020 00:00:00 GMT\r\nAccept-Ranges: bytes\r\nConnection: close\r\n\r\n";
            if (Send(client, response.data(), response.size()) && !head) Send(client, uploaded.data(), uploaded.size());
            return;
        }
        if (request.find(" /rest ") != std::string::npos || request.find(" /rss ") != std::string::npos)
        {
            const unsigned version = changes.load();
            const std::string body = request.find(" /rest ") != std::string::npos ?
                "{\"version\":" + std::to_string(version) + "}" :
                "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>AtomDL</title><link>http://example.org</link><description>Revision " +
                std::to_string(version) + "</description></channel></rss>";
            const std::string response = "HTTP/1.1 200 OK\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
            if (Send(client, response.data(), response.size()) && !head) Send(client, body.data(), body.size());
            return;
        }
        if (request.find(" /conditional ") != std::string::npos && field("if-none-match") == "\"atomdl-fixture\"")
        {
            const std::string response = "HTTP/1.1 304 Not Modified\r\nETag: \"atomdl-fixture\"\r\nConnection: close\r\n\r\n";
            Send(client, response.data(), response.size());
            return;
        }
        if (request.find(" /chunked ") != std::string::npos)
        {
            const std::string response = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n";
            if (!Send(client, response.data(), response.size()) || head) return;
            for (std::size_t i = 0; i < payload.size(); i += 4096)
            {
                const std::size_t size = (std::min)(std::size_t{4096}, payload.size() - i);
                std::ostringstream header;
                header << std::hex << size << "\r\n";
                const std::string prefix = header.str();
                if (!Send(client, prefix.data(), prefix.size()) || !Send(client, payload.data()+i, size) || !Send(client, "\r\n", 2)) return;
            }
            Send(client, "0\r\n\r\n", 5);
            return;
        }
        if (request.find(" /sparse ") != std::string::npos)
        {
            constexpr std::uint64_t total = 100ULL * 1024 * 1024 * 1024;
            std::uint64_t first = 0, last = total - 1;
            const std::string requested = field("range");
            const bool ranged = !requested.empty();
            if (ranged)
            {
                const auto dash = requested.find('-');
                first = std::stoull(requested.substr(6, dash - 6));
                if (dash + 1 < requested.size()) last = std::stoull(requested.substr(dash + 1));
            }
            if (first > last || last >= total || (!head && (!ranged || last-first+1 > 1024*1024))) return;
            std::string response = ranged ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n";
            response += "Accept-Ranges: bytes\r\nLast-Modified: Wed, 01 Jan 2020 00:00:00 GMT\r\nETag: \"sparse-100g\"\r\nContent-Length: " +
                std::to_string(last-first+1) + "\r\nConnection: close\r\n";
            if (ranged) { ++ranges; response += "Content-Range: bytes " + std::to_string(first) + "-" + std::to_string(last) + "/" + std::to_string(total) + "\r\n"; }
            response += "\r\n";
            if (!Send(client,response.data(),response.size()) || head) return;
            std::vector<char> data(static_cast<std::size_t>(last-first+1));
            for (std::size_t i = 0; i < data.size(); ++i) data[i] = static_cast<char>(((first+i)*31+17)%251);
            Send(client,data.data(),data.size());
            return;
        }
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

    std::mutex uploadMutex;
    std::vector<char> uploaded;
    std::vector<char> payload;
    DWORD delay;
    SOCKET listener = INVALID_SOCKET;
    unsigned short port = 0;
    std::atomic<bool> stopping{false};
    std::thread thread;
    std::vector<std::thread> clients;
};
