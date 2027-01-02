#pragma once

#include <jni.h>

#include <memory>
#include <string>

namespace BloodedVR::Net {
    struct Address {
        const char* host;
        int port;
        bool secure;
    };

    void UseJava(JavaVM* vm);

    class Socket {
    public:
        explicit Socket(const Address& address);
        ~Socket();
        Socket(const Socket&) = delete;
        Socket& operator=(const Socket&) = delete;

        void Write(const std::string& bytes);
        void SetReadWait(int milliseconds);
        bool Read(std::string& into);

    private:
        struct Body;
        std::unique_ptr<Body> body;
    };
}
