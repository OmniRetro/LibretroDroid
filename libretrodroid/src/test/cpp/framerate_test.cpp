#include <cstdio>

#include "../../main/cpp/framerate.h"

using libretrodroid::frameRateAfterPictureChange;

static int failures = 0;

static void check(bool condition, const char* behaviour) {
    printf("%s: %s\n", condition ? "ok" : "FAILED", behaviour);
    if (!condition) {
        failures++;
    }
}

int main() {
    double coreRate = 119.88;
    int questions = 0;
    auto askCore = [&]() {
        questions++;
        return coreRate;
    };

    check(frameRateAfterPictureChange("dolphin-emu", 119.88, askCore) == 119.88, "takes the rate Dolphin starts with");
    coreRate = 59.94;
    check(frameRateAfterPictureChange("dolphin-emu", std::nullopt, askCore) == 59.94, "takes the rate Dolphin corrects without announcing it");
    check(frameRateAfterPictureChange("dolphin-emu", 119.88, askCore) == 59.94, "prefers the rate Dolphin has now to the one it announced");

    questions = 0;
    check(frameRateAfterPictureChange("Flycast", 59.94, askCore) == 59.94, "takes the rate another core announces");
    check(!frameRateAfterPictureChange("Flycast", std::nullopt, askCore).has_value(), "keeps the rate of another core that only resizes its picture");
    check(questions == 0, "never asks another core");

    return failures == 0 ? 0 : 1;
}
