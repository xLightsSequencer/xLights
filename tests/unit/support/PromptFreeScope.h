#pragma once

#include "render/GPURenderUtils.h"

// Turns GPU rendering off on a backend that only queues the memory it frees (Vulkan). Layers in
// its memory are kept while idle, so a test of what a release gives back can't use it.
struct PromptFreeScope {
    bool saved = GPURenderUtils::IsPreferenceEnabled();

    PromptFreeScope() {
        if (!GPURenderUtils::FreesPromptly()) {
            GPURenderUtils::SetEnabled(false);
        }
    }
    ~PromptFreeScope() { GPURenderUtils::SetEnabled(saved); }
    PromptFreeScope(const PromptFreeScope&) = delete;
    PromptFreeScope& operator=(const PromptFreeScope&) = delete;
};
