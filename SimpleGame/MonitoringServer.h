#pragma once
#include <memory>
#include <string>

namespace Monitoring
{
    class Server
    {
    public:
        Server();
        ~Server();
        Server(const Server&) = delete;
        Server& operator=(const Server&) = delete;
        bool Start(unsigned short port, const std::wstring& dashboardPath);
        void Publish(std::string json);
        void Stop();
        std::string Error() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}