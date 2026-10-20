#include "stdafx.h"
#include "MonitoringServer.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <thread>
#include <mutex>
#include <atomic>
#include <fstream>
#include <sstream>
#include <iostream>
#include <chrono>
#pragma comment(lib, "Ws2_32.lib")

namespace Monitoring
{
    struct Server::Impl
    {
        SOCKET listener = INVALID_SOCKET;
        bool winsock = false;
        std::atomic<bool> stopping{false};
        std::thread worker;
        std::mutex mutex;
        std::string json = "{\"type\":\"waiting\"}", html, error;

        void Reply(SOCKET client, const char* status, const char* type, const std::string& body)
        {
            std::string response = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type +
                                   "\r\nContent-Length: " + std::to_string(body.size()) +
                                   "\r\nCache-Control: no-store\r\nConnection: "
                                   "close\r\nX-Content-Type-Options: nosniff\r\n\r\n" +
                                   body;
            std::size_t sent = 0;
            while (sent < response.size() && !stopping)
            {
                int n = send(
                    client, response.data() + sent, static_cast<int>(response.size() - sent), 0);
                if (n <= 0)
                {
                    return;
                }
                sent += n;
            }
        }

        void Run()
        {
            while (!stopping)
            {
                fd_set readable;
                FD_ZERO(&readable);
                FD_SET(listener, &readable);
                timeval timeout{0, 200000};
                if (select(0, &readable, nullptr, nullptr, &timeout) <= 0)
                {
                    continue;
                }
                SOCKET client = accept(listener, nullptr, nullptr);
                if (client == INVALID_SOCKET)
                {
                    continue;
                }
                DWORD milliseconds = 500;
                setsockopt(client,
                           SOL_SOCKET,
                           SO_RCVTIMEO,
                           reinterpret_cast<char*>(&milliseconds),
                           sizeof(milliseconds));
                setsockopt(client,
                           SOL_SOCKET,
                           SO_SNDTIMEO,
                           reinterpret_cast<char*>(&milliseconds),
                           sizeof(milliseconds));
                std::string request;
                char buffer[2048];
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                while (request.find("\r\n\r\n") == std::string::npos && request.size() < 8192 &&
                       !stopping && std::chrono::steady_clock::now() < deadline)
                {
                    const int n = recv(client, buffer, sizeof(buffer), 0);
                    if (n <= 0)
                    {
                        break;
                    }
                    request.append(buffer, n);
                }
                if (request.find("\r\n\r\n") == std::string::npos || request.size() >= 8192)
                {
                    Reply(client,
                          "400 Bad Request",
                          "application/json; charset=utf-8",
                          "{\"error\":\"invalid_request\"}");
                }
                else
                {
                    std::istringstream line(request);
                    std::string method, path, version;
                    line >> method >> path >> version;
                    path = path.substr(0, path.find('?'));
                    if (method != "GET")
                    {
                        Reply(client,
                              "405 Method Not Allowed",
                              "application/json; charset=utf-8",
                              "{\"error\":\"read_only\"}");
                    }
                    else if (path == "/" || path == "/index.html")
                    {
                        Reply(client, "200 OK", "text/html; charset=utf-8", html);
                    }
                    else if (path == "/api/state")
                    {
                        std::string snapshot;
                        {
                            std::lock_guard<std::mutex> lock(mutex);
                            snapshot = json;
                        }
                        Reply(client, "200 OK", "application/json; charset=utf-8", snapshot);
                    }
                    else if (path == "/api/health")
                    {
                        Reply(client,
                              "200 OK",
                              "application/json; charset=utf-8",
                              "{\"status\":\"ok\",\"transport\":\"http-json\",\"intervalMs\":500}");
                    }
                    else
                    {
                        Reply(client,
                              "404 Not Found",
                              "application/json; charset=utf-8",
                              "{\"error\":\"not_found\"}");
                    }
                }
                shutdown(client, SD_BOTH);
                closesocket(client);
            }
        }
    };

    Server::Server()
        : impl(new Impl)
    {
    }

    Server::~Server()
    {
        Stop();
    }

    bool Server::Start(unsigned short port, const std::wstring& dashboardPath)
    {
        Stop();
        std::ifstream file(dashboardPath.c_str(), std::ios::binary);
        if (!file)
        {
            impl->error = "Monitoring/index.html missing next to executable. Rebuild the project.";
            return false;
        }
        impl->html.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        {
            impl->error = "WSAStartup failed.";
            return false;
        }
        impl->winsock = true;
        impl->listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        BOOL exclusive = TRUE;
        setsockopt(impl->listener,
                   SOL_SOCKET,
                   SO_EXCLUSIVEADDRUSE,
                   reinterpret_cast<char*>(&exclusive),
                   sizeof(exclusive));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (impl->listener == INVALID_SOCKET ||
            bind(impl->listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ==
                SOCKET_ERROR ||
            listen(impl->listener, 8) == SOCKET_ERROR)
        {
            impl->error = "Cannot listen on 127.0.0.1:" + std::to_string(port) + " (Winsock " +
                          std::to_string(WSAGetLastError()) + "). Use --monitor-port <port>.";
            Stop();
            return false;
        }
        impl->stopping = false;
        impl->error.clear();
        impl->worker = std::thread(
            [this]
            {
                impl->Run();
            });
        return true;
    }

    void Server::Publish(std::string json)
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        impl->json = std::move(json);
    }

    void Server::Stop()
    {
        impl->stopping = true;
        if (impl->worker.joinable())
        {
            impl->worker.join();
        }
        if (impl->listener != INVALID_SOCKET)
        {
            closesocket(impl->listener);
            impl->listener = INVALID_SOCKET;
        }
        if (impl->winsock)
        {
            WSACleanup();
            impl->winsock = false;
        }
    }

    std::string Server::Error() const
    {
        return impl->error;
    }
}
