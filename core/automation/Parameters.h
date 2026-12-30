#pragma once
/// \file Parameters.h  The universal parameter system. Any module can register a parameter;
/// automation, project files and generic editors then work with it without further changes.
#include <string>
#include <string_view>
#include <vector>

namespace va {

struct ParameterDescriptor {
    std::string id;       ///< Stable identifier stored in project files, such as "tempo.scale".
    std::string name;     ///< Display name.
    std::string category; ///< One of the interpretation categories.
    std::string unit;
    double minimum = 0.0;
    double maximum = 1.0;
    double defaultValue = 0.0;
};

class ParameterRegistry {
public:
    /// Returns false when the id is already taken or the range is invalid.
    bool add(ParameterDescriptor descriptor);
    [[nodiscard]] const ParameterDescriptor* find(std::string_view id) const noexcept;
    [[nodiscard]] const std::vector<ParameterDescriptor>& all() const noexcept { return items_; }
    /// The parameters implemented in this version. Every one of them affects playback.
    static ParameterRegistry createDefault();
private:
    std::vector<ParameterDescriptor> items_;
};

namespace params {
inline constexpr const char* kTempoScale = "tempo.scale";
inline constexpr const char* kDynamicsLevel = "dynamics.level";
inline constexpr const char* kDynamicsRange = "dynamics.range";
inline constexpr const char* kHumanizeAmount = "humanize.amount";
inline constexpr const char* kLeftHand = "dynamics.leftHand";
inline constexpr const char* kRightHand = "dynamics.rightHand";
} // namespace params

} // namespace va
