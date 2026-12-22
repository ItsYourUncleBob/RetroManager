#include "Browser/BrowserSearch.h"

#include <string>
#include <vector>

#include "Browser/BrowserEntryOrder.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

BrowserSearchResult BrowserSearch::Find(const MemFileTree& tree, std::string_view text, std::size_t limit)
{
    BrowserSearchResult result;
    const std::string needle = GenericData::StringUtil::ToLowerAscii(text);
    if (needle.empty())
        return result;
    const MemFileNode* root = tree.Find(tree.RootPath());
    if (root == nullptr)
        return result;
    struct Frame
    {
        const MemFileNode* node;
        std::string path;
    };
    std::vector<Frame> stack;
    stack.push_back(Frame{root, tree.RootPath()});
    while (!stack.empty())
    {
        const Frame frame = std::move(stack.back());
        stack.pop_back();
        // Children come out in order: the stack takes them reversed.
        std::vector<Frame> below;
        for (const auto& child : frame.node->children)
        {
            std::string path = SharePath::Join(frame.path, child->entry.name);
            if (GenericData::StringUtil::ToLowerAscii(child->entry.name).find(needle) != std::string::npos)
            {
                ++result.totalMatches;
                if (result.hits.size() < limit)
                    result.hits.push_back(BrowserSearchHit{path, child->entry});
            }
            if (!child->children.empty())
                below.push_back(Frame{child.get(), std::move(path)});
        }
        for (auto it = below.rbegin(); it != below.rend(); ++it)
            stack.push_back(std::move(*it));
    }
    return result;
}

} // namespace RetroManager
