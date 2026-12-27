#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "Identify/DatCharReader.h"

namespace RetroManager
{

struct XmlAttribute
{
    std::string name;
    std::string value;
};

// What an XmlTagScanner reports. All calls come from the thread that runs the scanner.
class XmlTagHandler
{
public:
    virtual ~XmlTagHandler() = default;

    // A start tag with its attributes (the first `count` of `attributes`; valid during the call only). `selfClosing` is true for "<a/>": no
    // end tag follows, the handler closes the element itself. Return false to stop reading.
    virtual bool OnStartElement(const std::string& name, const std::vector<XmlAttribute>& attributes, std::size_t count, bool selfClosing) = 0;
    // An end tag, as written.
    virtual void OnEndTag(const std::string& name) = 0;
    // Where character data (entities decoded, CDATA included) goes; null when the handler wants none.
    virtual std::string* TextTarget() = 0;
    // The text ended inside a tag.
    virtual void OnProblem(const std::string& text) = 0;
    // A block of the file could not be read.
    virtual void OnUnreadable() = 0;
    // The cancel flag was seen.
    virtual void OnCancelled() = 0;
    // The input ended (not when the scanner stopped, was cancelled or hit a cut tag). `readFailed`: the end was a read error.
    virtual void OnEndOfInput(bool readFailed) = 0;
};

// The lexer of the streaming XML readers (the DAT reader and the MAME dependency reader): a small scanner over the bytes of a DatCharReader,
// never a document in memory. It knows comments, processing instructions, CDATA, a DOCTYPE with an internal subset, the five entities and
// numeric references, quoted and bare attribute values. It builds no tree and checks no nesting: that is the handler's business.
class XmlTagScanner
{
public:
    XmlTagScanner(DatCharReader& input, XmlTagHandler& handler, const std::atomic<bool>* cancel) : m_in(input), m_handler(handler), m_cancel(cancel) {}

    void Run();

private:
    bool Markup();
    bool Cut();
    bool SkipUntil(const char* terminator);
    bool Declaration();
    bool EndTag();
    bool StartTag(char first);
    bool ReadAttribute();
    void ReadEntity(std::string& into);

    DatCharReader& m_in;
    XmlTagHandler& m_handler;
    const std::atomic<bool>* m_cancel;
    std::vector<XmlAttribute> m_attributes;
    std::size_t m_attributeCount = 0;
    bool m_stopped = false;
};

} // namespace RetroManager
