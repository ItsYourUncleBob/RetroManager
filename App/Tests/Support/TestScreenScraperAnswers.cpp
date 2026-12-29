#include "Support/TestScreenScraperAnswers.h"

namespace RetroManagerTests
{

RetroManager::ScreenScraperCredentials TestScreenScraperAnswers::Credentials()
{
    return {DevId, DevPassword, UserName, UserPassword};
}

bool TestScreenScraperAnswers::LeaksCredential(const std::string& text)
{
    for (const char* secret : {DevId, DevPassword, UserName, UserPassword})
    {
        if (text.find(secret) != std::string::npos)
            return true;
    }
    return false;
}

std::string TestScreenScraperAnswers::EchoedCommand()
{
    return std::string("https://api.screenscraper.fr/api2/jeuInfos.php?devid=") + DevId + "&devpassword=" + DevPassword +
           "&softname=RetroManager&output=json&ssid=" + UserName + "&sspassword=" + UserPassword + "&systemeid=4&romnom=Zeta%20Quest.sfc";
}

std::string TestScreenScraperAnswers::UserInfo()
{
    return R"({"header":{"APIversion":"2.0","dateTime":"2026-01-02 03:04:05","commandRequested":")" + EchoedCommand() +
           R"(","success":"true","error":""},"response":{"ssuser":{"id":")" + std::string(UserName) +
           R"(","niveau":"3","contribution":"0","uploadsysteme":"0","maxthreads":"4","maxdownloadspeed":"2000","requeststoday":"120",)"
           R"("requestskotoday":"5","maxrequestspermin":"60","maxrequestsperday":"20000","maxrequestskoperday":"2000","favregion":"eu"}}})";
}

std::string TestScreenScraperAnswers::GameInfo()
{
    const std::string media1 = std::string("https://api.screenscraper.fr/api2/mediaJeu.php?devid=") + DevId + "&devpassword=" + DevPassword +
                               "&softname=RetroManager&ssid=" + UserName + "&sspassword=" + UserPassword + "&systemeid=4&jeuid=12345&media=box-2D(wor)";
    return R"({"header":{"APIversion":"2.0","commandRequested":")" + EchoedCommand() + R"(","success":"true","error":""},)"
           R"("response":{"serveurs":{"cpu1":"10","threadsmin":"20","maxthreadfornonmember":"1"},)"
           R"("ssuser":{"id":")" + std::string(UserName) + R"(","niveau":"3","maxthreads":"4","requeststoday":"120"},)"
           R"("jeu":{"id":"12345","romid":"777","notgame":"false",)"
           R"("noms":[{"region":"jp","text":"Zeta Quest JP"},{"region":"wor","text":"Zeta Quest"}],)"
           R"("systeme":{"id":"4","text":"Example System"},)"
           R"("synopsis":[{"langue":"en","text":"A made-up game."}],)"
           R"("medias":[)"
           R"({"id":"1","type":"box-2D","parent":"jeu","url":")" + media1 + R"(","region":"wor","crc":"AABBCCDD","md5":"0123456789abcdef0123456789abcdef","sha1":"0123456789abcdef0123456789abcdef01234567","size":"123456","format":"png"},)"
           R"({"id":"2","type":"box-2D","parent":"jeu","url":")" + media1 + R"(","region":"us","crc":"11223344","md5":"","sha1":"","size":"2048","format":"jpg"},)"
           R"({"id":"3","type":"support-2D","parent":"jeu","url":")" + media1 + R"(","region":"eu","support":"2","crc":"55667788","size":4096,"format":"png"},)"
           R"({"id":"4","type":"wheel","parent":"systeme","region":"wor","crc":"99AABBCC","size":"512","format":"png"},)"
           R"({"id":"5","type":"video","parent":"jeu","region":"","format":"mp4"})"
           R"(]}}})";
}

std::string TestScreenScraperAnswers::GameInfoWithFiles(const std::string& videoSize, const std::string& manualSize)
{
    const auto size = [](const std::string& text) { return text.empty() ? std::string() : R"("size":")" + text + R"(",)"; };
    return R"({"header":{"APIversion":"2.0","commandRequested":")" + EchoedCommand() + R"(","success":"true","error":""},)"
           R"("response":{"serveurs":{"cpu1":"10","threadsmin":"20","maxthreadfornonmember":"1"},)"
           R"("ssuser":{"id":")" + std::string(UserName) + R"(","niveau":"3","maxthreads":"4","requeststoday":"120"},)"
           R"("jeu":{"id":"12345","romid":"777","notgame":"false",)"
           R"("noms":[{"region":"wor","text":"Zeta Quest"}],)"
           R"("systeme":{"id":"4","text":"Example System"},)"
           R"("medias":[)"
           R"({"id":"1","type":"video","parent":"jeu","region":"wor","crc":"AABBCCDD",)" + size(videoSize) + R"("format":"mp4"},)"
           R"({"id":"2","type":"video-normalized","parent":"jeu","region":"wor","crc":"11223344",)" + size(videoSize) + R"("format":"mp4"},)"
           R"({"id":"3","type":"manuel","parent":"jeu","region":"wor","crc":"55667788",)" + size(manualSize) + R"("format":"pdf"})"
           R"(]}}})";
}

std::string TestScreenScraperAnswers::SystemList()
{
    return R"({"header":{"commandRequested":")" + EchoedCommand() + R"("},"response":{"systemes":[)"
           R"({"id":4,"noms":{"nom_eu":"Example Console","nom_us":"Example Console US"},"medias":[{"type":"photo","parent":"systeme","region":"wor","crc":"01020304","size":"900","format":"png"}]},)"
           R"({"id":57,"noms":{"nom_recalbox":"Other Machine"},"medias":[]})"
           R"(]}})";
}

} // namespace RetroManagerTests
