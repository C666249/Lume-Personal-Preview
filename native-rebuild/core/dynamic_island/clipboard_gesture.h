#pragma once
#include <cstdint>
#include <cstdlib>
namespace lume::dynamic_island {
class ClipboardGesture final {
public:
    enum class Intent { None, Reorder, Export };
    static constexpr std::uint64_t HoldMs=400;
    void Begin(std::uint64_t id,std::uint64_t now,int x,int y) noexcept {id_=id;at_=now;x_=x;y_=y;intent_=Intent::None;}
    void Reset() noexcept {id_=0;intent_=Intent::None;}
    std::uint64_t Id() const noexcept {return id_;}
    Intent Move(std::uint64_t now,int x,int y,int thresholdX,int thresholdY) noexcept {
        if(!id_)return Intent::None;
        if(intent_!=Intent::None)return intent_;
        if(std::abs(x-x_)<thresholdX&&std::abs(y-y_)<thresholdY)return Intent::None;
        intent_=now>=at_&&now-at_>=HoldMs?Intent::Export:Intent::Reorder;
        return intent_;
    }
private:
    std::uint64_t id_=0,at_=0;
    int x_=0,y_=0;
    Intent intent_=Intent::None;
};
}
