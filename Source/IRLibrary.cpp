#include "IRLibrary.h"

#include <cctype>
#include <stdexcept>
#include <system_error>

namespace cabmicir
{
IRLibrary::IRLibrary(IRFilenamePattern p) { setPattern(std::move(p)); }

void IRLibrary::setPattern(IRFilenamePattern p)
{
    try
    {
        std::regex compiled(p.expression, std::regex::ECMAScript | std::regex::icase);
        if (std::regex mark_count(p.expression, std::regex::ECMAScript); mark_count.mark_count() < 6)
            throw std::invalid_argument("IR filename regex must provide at least six capture groups");
        pattern = std::move(p);
        compiledPattern = std::move(compiled);
    }
    catch (const std::regex_error& e)
    {
        throw std::invalid_argument(std::string("Invalid IR filename regex: ") + e.what());
    }
}

std::optional<IRMetadata> IRLibrary::parseFilename(std::string_view input) const
{
    std::string filename(input);
    const auto slash = filename.find_last_of("/\\");
    if (slash != std::string::npos)
        filename.erase(0, slash + 1);

    const auto dot = filename.find_last_of('.');
    if (dot == std::string::npos)
        return std::nullopt;

    const auto extension = filename.substr(dot);
    if (extension.size() != 4
        || std::tolower(static_cast<unsigned char>(extension[1])) != 'w'
        || std::tolower(static_cast<unsigned char>(extension[2])) != 'a'
        || std::tolower(static_cast<unsigned char>(extension[3])) != 'v')
        return std::nullopt;

    filename.erase(dot);

    std::smatch match;
    if (!std::regex_match(filename, match, compiledPattern))
        return std::nullopt;

    try
    {
        IRMetadata result;
        result.fileName = std::string(input);
        result.ampFamily = match[1].str();
        result.cabinetModel = match[2].str();
        result.speakerModel = match[3].str();
        result.micModel = match[4].str();
        result.x = std::stod(match[5].str());
        result.y = std::stod(match[6].str());
        result.variant = match.size() > 7 && match[7].matched ? match[7].str().substr(1) : "";
        return result;
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}
} // namespace cabmicir
