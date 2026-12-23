#pragma once
#include "audio/Wasapi.h"
#include <string>
#include <vector>

namespace mono {
struct Endpoint { std::wstring id, name; };
struct Routes {
    Endpoint output;
    std::vector<Endpoint> inputs;
};
enum class LiveState { starting, waiting, signal };
Routes enumerateRoutes();
void live(const Endpoint& source, const Endpoint& target, Settings settings,
          const std::atomic<Request>& request, std::atomic<LiveState>& state);
// Validate the chosen endpoints without starting either stream.
void checkRoute(const Endpoint& source, const Endpoint& target);
}
