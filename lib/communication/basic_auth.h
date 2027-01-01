#pragma once

#include <string>

#include <esp_http_server.h>

bool checkBasicAuth(httpd_req_t* request,
                    const char* expectedUsername,
                    const std::string& expectedPassword);
void prepareBasicAuthChallenge(httpd_req_t* request, const char* realm);
