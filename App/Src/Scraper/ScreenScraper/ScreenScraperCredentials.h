#pragma once

#include <string>

namespace RetroManager
{

// What a ScreenScraper client sends with every request. The developer pair identifies the application; the user pair is the
// person's account and may be empty (anonymous access, which the server often closes under load). Every value is a secret: none of
// them is put into an error text, a log line or a file.
struct ScreenScraperCredentials
{
    std::string devId;
    std::string devPassword;
    std::string userName;
    std::string userPassword;
};

} // namespace RetroManager
