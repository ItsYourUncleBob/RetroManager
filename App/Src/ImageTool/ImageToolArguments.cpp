#include "ImageTool/ImageToolArguments.h"

#include <charconv>
#include <format>
#include <string_view>
#include <vector>

namespace RetroManager
{

using GenericData::Error;

namespace
{

// "--name value" or "--name=value". Sets `value` and advances `index` past a separate value.
bool TakeValue(std::span<const std::string> arguments, std::size_t& index, std::string_view name, std::string& value, bool& missing)
{
    const std::string& argument = arguments[index];
    if (argument == name)
    {
        if (index + 1 >= arguments.size())
        {
            missing = true;
            return true;
        }
        value = arguments[++index];
        return true;
    }
    if (argument.size() > name.size() + 1 && argument.starts_with(name) && argument[name.size()] == '=')
    {
        value = argument.substr(name.size() + 1);
        return true;
    }
    return false;
}

bool NeedsImage(ImageToolCommand command)
{
    return command != ImageToolCommand::Help && command != ImageToolCommand::Version;
}

// The arguments of merge-plan (image, collection) and merge-apply (plan, image, collection).
std::expected<ImageToolOptions, Error> MergeArguments(ImageToolOptions options, const std::string& name, const std::vector<std::string>& positional,
                                                      bool haveTo)
{
    const bool planning = options.command == ImageToolCommand::MergePlan;
    if (haveTo || options.flat || options.strip != 0 || options.raw || options.recursive || options.fromStdin || !options.fromListFile.empty()
        || !options.include.empty() || !options.exclude.empty())
        return std::unexpected(Error(std::format("an option that '{}' does not take (try 'help')", name)));
    if (positional.size() != (planning ? 2u : 3u))
    {
        return std::unexpected(Error(std::format("'{}' takes {}", name, planning ? "the image and the collection folder"
                                                                                  : "the plan, the image and the collection folder")));
    }
    if (planning)
    {
        if (options.dryRun)
            return std::unexpected(Error("--dry-run is for 'merge-apply'"));
        if (options.plan.empty())
            return std::unexpected(Error("'merge-plan' needs --out <plan.csv>"));
        options.image = positional[0];
        options.collection = positional[1];
        return options;
    }
    if (!options.plan.empty() || !options.lists.empty() || !options.systems.empty())
        return std::unexpected(Error("--out, --lists and --system are for 'merge-plan'"));
    options.plan = positional[0];
    options.image = positional[1];
    options.collection = positional[2];
    return options;
}

} // namespace

std::expected<ImageToolOptions, Error> ImageToolArguments::Parse(std::span<const std::string> arguments)
{
    ImageToolOptions options;
    if (arguments.empty())
        return std::unexpected(Error("no command given (try 'help')"));

    const std::string& name = arguments[0];
    if (name == "help" || name == "--help" || name == "-h" || name == "/?")
        options.command = ImageToolCommand::Help;
    else if (name == "--version")
        options.command = ImageToolCommand::Version;
    else if (name == "partitions")
        options.command = ImageToolCommand::Partitions;
    else if (name == "list")
        options.command = ImageToolCommand::List;
    else if (name == "hash")
        options.command = ImageToolCommand::Hash;
    else if (name == "cat")
        options.command = ImageToolCommand::Cat;
    else if (name == "extract")
        options.command = ImageToolCommand::Extract;
    else if (name == "extract-tree")
        options.command = ImageToolCommand::ExtractTree;
    else if (name == "merge-plan")
        options.command = ImageToolCommand::MergePlan;
    else if (name == "merge-apply")
        options.command = ImageToolCommand::MergeApply;
    else
        return std::unexpected(Error(std::format("unknown command '{}' (try 'help')", name)));

    std::vector<std::string> positional;
    bool optionsEnded = false;
    bool haveTo = false;
    for (std::size_t i = 1; i < arguments.size(); ++i)
    {
        const std::string& argument = arguments[i];
        if (optionsEnded || argument == "-" || argument.empty() || argument[0] != '-')
        {
            if (!optionsEnded && argument == "-")
                options.fromStdin = true;
            else
                positional.push_back(argument);
            continue;
        }
        if (argument == "--")
        {
            optionsEnded = true;
            continue;
        }
        if (argument == "--recursive" || argument == "-r")
        {
            options.recursive = true;
            continue;
        }
        if (argument == "--flat")
        {
            options.flat = true;
            continue;
        }
        if (argument == "--dry-run")
        {
            options.dryRun = true;
            continue;
        }
        if (argument == "--raw")
        {
            options.raw = true;
            continue;
        }
        if (argument == "--quiet" || argument == "-q")
        {
            options.quiet = true;
            continue;
        }

        std::string value;
        bool missing = false;
        std::string_view matched;
        for (const std::string_view candidate : {"--to", "--from-list", "--strip", "--include", "--exclude", "--out", "--lists", "--system"})
        {
            if (TakeValue(arguments, i, candidate, value, missing))
            {
                matched = candidate;
                break;
            }
        }
        if (matched.empty())
            return std::unexpected(Error(std::format("unknown option '{}'", argument)));
        if (missing)
            return std::unexpected(Error(std::format("option {} needs a value", matched)));
        if (matched == "--to")
        {
            options.to = value;
            haveTo = true;
        }
        else if (matched == "--from-list")
        {
            if (value == "-")
                options.fromStdin = true;
            else
                options.fromListFile = value;
        }
        else if (matched == "--strip")
        {
            int number = 0;
            const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), number);
            if (ec != std::errc() || end != value.data() + value.size() || number < 0 || number > 64)
                return std::unexpected(Error(std::format("--strip needs a number from 0 to 64, not '{}'", value)));
            options.strip = number;
        }
        else if (matched == "--include")
            options.include.push_back(value);
        else if (matched == "--out")
            options.plan = value;
        else if (matched == "--lists")
            options.lists = value;
        else if (matched == "--system")
            options.systems.push_back(value);
        else
            options.exclude.push_back(value);
    }

    if (!NeedsImage(options.command))
        return options;

    if (options.command == ImageToolCommand::MergePlan || options.command == ImageToolCommand::MergeApply)
        return MergeArguments(std::move(options), name, positional, haveTo);
    if (!options.plan.empty() || !options.lists.empty() || !options.systems.empty())
        return std::unexpected(Error(std::format("--out, --lists and --system are for 'merge-plan', not '{}'", name)));
    if (options.dryRun)
        return std::unexpected(Error("--dry-run is for 'merge-apply'"));

    if (positional.empty())
        return std::unexpected(Error(std::format("'{}' needs the image file as its first argument", name)));
    options.image = positional.front();
    options.paths.assign(positional.begin() + 1, positional.end());

    const bool filters = !options.include.empty() || !options.exclude.empty();
    const bool usesList = options.command == ImageToolCommand::Hash || options.command == ImageToolCommand::Extract;
    if (!usesList && (options.fromStdin || !options.fromListFile.empty()))
        return std::unexpected(Error(std::format("'{}' does not take a list of paths", name)));
    if (filters && options.command != ImageToolCommand::List && options.command != ImageToolCommand::ExtractTree)
        return std::unexpected(Error(std::format("--include and --exclude are for 'list' and 'extract-tree', not '{}'", name)));
    if (options.recursive && options.command != ImageToolCommand::List)
        return std::unexpected(Error("--recursive is for 'list' (extract-tree always takes the whole tree)"));
    if (options.raw && options.command != ImageToolCommand::Hash)
        return std::unexpected(Error("--raw is for 'hash'"));
    const bool extracts = options.command == ImageToolCommand::Extract || options.command == ImageToolCommand::ExtractTree;
    if (!extracts && (haveTo || options.flat || options.strip != 0))
        return std::unexpected(Error(std::format("--to, --flat and --strip are for 'extract' and 'extract-tree', not '{}'", name)));
    if (options.command == ImageToolCommand::ExtractTree && (options.flat || options.strip != 0))
        return std::unexpected(Error("'extract-tree' keeps the structure below the folder's parent: --flat and --strip are for 'extract'"));
    if (extracts && (!haveTo || options.to.empty()))
        return std::unexpected(Error(std::format("'{}' needs --to <folder>", name)));
    if (options.flat && options.strip != 0)
        return std::unexpected(Error("--flat and --strip cannot be used together"));
    if (options.fromStdin && !options.fromListFile.empty())
        return std::unexpected(Error("the paths come either from standard input or from a list file, not both"));

    switch (options.command)
    {
    case ImageToolCommand::Partitions:
        if (!options.paths.empty())
            return std::unexpected(Error("'partitions' takes only the image"));
        break;
    case ImageToolCommand::List:
        if (options.paths.size() > 1)
            return std::unexpected(Error("'list' takes one folder"));
        if (options.paths.empty())
            options.paths.push_back("/");
        break;
    case ImageToolCommand::Cat:
    case ImageToolCommand::ExtractTree:
        if (options.paths.size() != 1)
            return std::unexpected(Error(std::format("'{}' takes exactly one path inside the image", name)));
        break;
    case ImageToolCommand::Hash:
    case ImageToolCommand::Extract:
        if (options.paths.empty() && !options.fromStdin && options.fromListFile.empty())
            return std::unexpected(Error(std::format("'{}' needs paths inside the image, --from-list <file> or '-' for standard input", name)));
        break;
    default:
        break;
    }
    return options;
}

} // namespace RetroManager
