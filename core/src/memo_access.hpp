#pragma once

#include <memory>

#include "revforge/memo.hpp"
#include "revforge/powertrain.hpp"

namespace revforge {

/**
 * Le mémo du module `T` rangé dans `memo`, ou, quand la configuration n'en a pas, un mémo vide pour ce seul appel : le même
 * calcul, refait. Ce qui en sort ne doit pas survivre à l'objet.
 */
template <typename T>
class MemoOr {
public:
    explicit MemoOr(Memo* memo) {
        if (memo != nullptr) {
            at_ = &memo->get<T>();
        } else {
            owned_ = std::make_unique<T>();
            at_ = owned_.get();
        }
    }
    MemoOr(const MemoOr&) = delete;
    MemoOr& operator=(const MemoOr&) = delete;

    T& operator*() const { return *at_; }
    T* operator->() const { return at_; }

private:
    std::unique_ptr<T> owned_;
    T* at_ = nullptr;
};

/**
 * Pour une fonction publique qui enchaîne beaucoup de calculs sur une même configuration (une courbe, une fiche, un essai) :
 * la configuration reliée à son mémo, ou, si elle n'en a pas, une copie reliée à un mémo local, le temps de l'appel. Rien de ce
 * qui en sort ne doit garder la copie.
 */
class LinkedPowertrain {
public:
    explicit LinkedPowertrain(const Powertrain& given) : at_(&given) {
        if (given.engine.memo.memo != nullptr) return;
        own_ = std::make_unique<Memo>();
        copy_ = std::make_unique<Powertrain>(given);
        copy_->engine.memo.memo = own_.get();
        at_ = copy_.get();
    }
    LinkedPowertrain(const LinkedPowertrain&) = delete;
    LinkedPowertrain& operator=(const LinkedPowertrain&) = delete;

    const Powertrain& operator*() const { return *at_; }

private:
    std::unique_ptr<Memo> own_;
    std::unique_ptr<Powertrain> copy_;
    const Powertrain* at_;
};

}  // namespace revforge
