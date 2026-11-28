#include "revforge/memo.hpp"

namespace revforge {

Memo::~Memo() { clear(); }

void Memo::clear() {
    for (int i = 0; i < kSlots; ++i) {
        if (slots_[i] != nullptr) release_[i](slots_[i]);
        slots_[i] = nullptr;
        release_[i] = nullptr;
    }
}

}  // namespace revforge
