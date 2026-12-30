// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Scraper/Media/AlternativeCandidates.h"

using namespace RetroManager;

TEST_SUITE("AlternativeCandidates")
{
    TEST_CASE("A single candidate that is the shown picture is no alternative (a video or a manual)")
    {
        AlternativeCandidates candidates("", "1234");
        CHECK_FALSE(candidates.Add("", "1234"));
        CHECK_FALSE(candidates.Any());
        CHECK(candidates.Others() == 0);
    }

    TEST_CASE("Another picture is an alternative, the same one offered twice counts once")
    {
        AlternativeCandidates candidates("", "1234");
        CHECK(candidates.Add("", "5678"));
        CHECK_FALSE(candidates.Add("", "5678"));
        CHECK(candidates.Add("http://example.test/a.png", "9999"));
        CHECK_FALSE(candidates.Add("http://example.test/a.png", ""));
        CHECK(candidates.Others() == 2);
    }

    TEST_CASE("Nothing shown (an empty slot, or a local image no source offers): every candidate counts")
    {
        AlternativeCandidates candidates("", "");
        CHECK_FALSE(candidates.Any());
        CHECK(candidates.Add("", "42"));
        CHECK(candidates.Any());
        // A candidate with neither a URL nor a CRC cannot be matched with anything: it is its own picture.
        CHECK(candidates.Add("", ""));
        CHECK(candidates.Add("", ""));
        CHECK(candidates.Others() == 3);
    }

    TEST_CASE("The shown picture is recognised by URL as well as by CRC")
    {
        AlternativeCandidates candidates("http://example.test/shown.png", "");
        CHECK_FALSE(candidates.Add("http://example.test/shown.png", "777"));
        CHECK(candidates.Add("http://example.test/other.png", "777"));
    }
}
