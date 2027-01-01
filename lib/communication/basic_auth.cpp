#include "basic_auth.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {
    const size_t MAX_AUTHORIZATION_HEADER_LENGTH = 1024;

    int base64Value(char character) {
        if(character >= 'A' && character <= 'Z') {
            return character - 'A';
        }
        if(character >= 'a' && character <= 'z') {
            return character - 'a' + 26;
        }
        if(character >= '0' && character <= '9') {
            return character - '0' + 52;
        }
        if(character == '+') {
            return 62;
        }
        if(character == '/') {
            return 63;
        }
        return -1;
    }

    bool decodeBase64(const char* input, std::string& output) {
        output.clear();
        int value = 0;
        int bits = 0;
        for(const char* pointer = input; *pointer != '\0'; pointer++) {
            if(*pointer == '=') {
                break;
            }
            int decoded = base64Value(*pointer);
            if(decoded < 0) {
                if(*pointer == '\r' || *pointer == '\n') {
                    continue;
                }
                return false;
            }
            value = (value << 6) | decoded;
            bits += 6;
            if(bits >= 8) {
                bits -= 8;
                output.push_back(static_cast<char>((value >> bits) & 0xFF));
                value &= (1 << bits) - 1;
            }
        }
        return true;
    }

    bool constantTimeEquals(const std::string& left, const std::string& right) {
        if(left.size() != right.size()) {
            return false;
        }

        unsigned char difference = 0;
        for(size_t index = 0; index < left.size(); index++) {
            difference |= static_cast<unsigned char>(left[index]) ^
                          static_cast<unsigned char>(right[index]);
        }
        return difference == 0;
    }
}

bool checkBasicAuth(httpd_req_t* request,
                    const char* expectedUsername,
                    const std::string& expectedPassword) {
    if(request == nullptr || expectedUsername == nullptr || expectedPassword.empty()) {
        return false;
    }

    size_t headerLength = httpd_req_get_hdr_value_len(request, "Authorization");
    if(headerLength <= 6 || headerLength > MAX_AUTHORIZATION_HEADER_LENGTH) {
        return false;
    }

    std::vector<char> header(headerLength + 1, '\0');
    if(httpd_req_get_hdr_value_str(request, "Authorization", header.data(), header.size()) != ESP_OK) {
        return false;
    }
    if(strncmp(header.data(), "Basic ", 6) != 0) {
        return false;
    }

    std::string decoded;
    if(!decodeBase64(header.data() + 6, decoded)) {
        return false;
    }

    size_t separator = decoded.find(':');
    if(separator == std::string::npos) {
        return false;
    }

    std::string username = decoded.substr(0, separator);
    std::string password = decoded.substr(separator + 1);
    bool usernameMatches = constantTimeEquals(username, std::string(expectedUsername));
    bool passwordMatches = constantTimeEquals(password, expectedPassword);
    return usernameMatches && passwordMatches;
}

void prepareBasicAuthChallenge(httpd_req_t* request, const char* realm) {
    if(request == nullptr) {
        return;
    }

    char challenge[128];
    snprintf(challenge, sizeof(challenge), "Basic realm=\"%s\"",
             realm != nullptr ? realm : "restricted");
    httpd_resp_set_status(request, "401 Unauthorized");
    httpd_resp_set_hdr(request, "WWW-Authenticate", challenge);
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "Connection", "close");
}
