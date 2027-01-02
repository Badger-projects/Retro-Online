// Small blocking HTTP/HTTPS client used by the RetroAchievements worker.
// Switch uses BSD sockets + the console's native SSL service (system CA store);
// the Windows host harness uses WinHTTP.
#pragma once

#include <string>

struct HttpResult {
    bool ok = false;      // transport completed and a response was parsed
    int status = 0;       // HTTP status code (0 when ok == false)
    std::string body;     // decoded response body
    std::string error;    // human-readable transport error when ok == false
};

// Performs one HTTP request (GET when body is empty and method is empty or
// "GET", POST otherwise). Redirects are not followed. Content-Type is only
// sent when non-empty. timeout_ms covers connect + transfer.
HttpResult http_request(const std::string& method, const std::string& url,
                        const std::string& body, const std::string& content_type,
                        const std::string& user_agent, int timeout_ms);
