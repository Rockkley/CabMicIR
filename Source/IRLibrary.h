#pragma once

#include <optional>
#include <regex>
#include <string>
#include <string_view>

namespace cabmicir
{
struct IRMetadata
{
    std::string fileName;
    std::string ampFamily;
    std::string cabinetModel;
    std::string speakerModel;
    std::string micModel;
    double x = 0.0;
    double y = 0.0;
    std::string variant;
};

struct IRFilenamePattern
{
    // Capture groups: amp, cabinet, speaker, mic, X, Y, optional variant.
    std::string expression = R"(^([^-]+)-([^-]+)-([^-]+)-([^-]+-[^-]+)-P([0-9]+)-([0-9]+)(-L)?$)";
};

class IRLibrary
{
public:
    explicit IRLibrary(IRFilenamePattern pattern = {});
    void setPattern(IRFilenamePattern pattern);
    [[nodiscard]] std::optional<IRMetadata> parseFilename(std::string_view filename) const;
    [[nodiscard]] const IRFilenamePattern& getPattern() const noexcept { return pattern; }

private:
    IRFilenamePattern pattern;
    std::regex compiledPattern;
};
} // namespace cabmicir
