#pragma once
#include <string_view>
namespace il {
enum class InputKind { Number, Name, Item };
struct InputRequest {InputKind kind;int index,limit;};
int numberInputMax(int digits) noexcept;
bool validInputName(std::string_view name,int maxCharacters) noexcept;
}
