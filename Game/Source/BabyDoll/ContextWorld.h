#pragma once
#include "World.h"

// Non-owning access to the stock editor's Play World. Reset never destroys it.
class ContextWorld
{
public:
    void Borrow(World* value) { borrowed = value; }
    bool IsBorrowed() const { return borrowed != nullptr; }
    void reset() { borrowed = nullptr; }
    World* get() const { return borrowed; }
    World* operator->() const { return borrowed; }
    World& operator*() const { return *borrowed; }
    explicit operator bool() const { return borrowed != nullptr; }
private:
    World* borrowed = nullptr;
};
