// SPDX-License-Identifier: AGPL-3.0-or-later
#include "clone/persistence/api.h"
#include "lgc.h"
#include "lstate.h"
#include "support/duel_fixture.h"
using namespace ocg::test;
// Lua frees garbage a few objects at a time, so between two steps a dead function can name functions that are gone.
void check_half_freed_garbage(Host &host) {
    auto source = setup(host, 100000001);
    auto *L = source->lua->lua_state;
    std::string functions = "return {";
    for (int i = 0; i < 1000; ++i)
        functions += "function() end,";
    require(luaL_loadstring(L, (functions + "}").c_str()) == LUA_OK, "functions did not compile");
    lua_pop(L, 1);
    // The collector starts to free at the newest object in use.
    lua_newtable(L);
    lua_setglobal(L, "newest");
    lua_gc(L, LUA_GCINC, 0, 0, 1);
    while (!issweepphase(G(L)))
        lua_gc(L, LUA_GCSTEP, 0);
    for (int step = 0; step < 15; ++step) {
        auto loaded = ocg::persistence::load(ocg::persistence::save(*source), callbacks(host));
        require(state(*loaded) == state(*source), "snapshot during a collection differs");
        lua_gc(L, LUA_GCSTEP, 0);
    }
    require(issweepphase(G(L)), "the collection ended too early to test");
}
int main(int argc, char **argv) {
    try {
        require(argc == 3, "expected scripts and fixtures paths");
        Host host;
        host.scripts = argv[1];
        host.fixtures = argv[2];
        host.load_cards();
        check_half_freed_garbage(host);
        auto source = setup(host, 100000001);
        for (int boundary = 0; boundary < 30 && !source->has_ended; ++boundary) {
            auto data = ocg::persistence::save(*source);
            auto loaded = ocg::persistence::load(data, callbacks(host));
            require(state(*loaded) == state(*source), "snapshot state differs");
            require(bytes(*loaded) == bytes(*source), "snapshot messages differ");
            auto action = response(*source);
            respond(*loaded, action);
            respond(*source, action);
            advance(*loaded);
            advance(*source);
            require(state(*loaded) == state(*source), "snapshot continuation state differs");
            require(bytes(*loaded) == bytes(*source), "snapshot continuation messages differ");
            if (!loaded->has_ended) {
                OCG_Checkpoint checkpoint = nullptr;
                require(!OCG_CreateCheckpoint(&checkpoint, loaded.get()),
                        "loaded duel took no checkpoint");
                respond(*loaded, response(*loaded));
                advance(*loaded);
                const bool restored = !OCG_RestoreCheckpoint(loaded.get(), checkpoint);
                OCG_DestroyCheckpoint(checkpoint);
                require(restored && state(*loaded) == state(*source),
                        "loaded duel restored from a checkpoint differs");
            }
            if (!source->has_ended) {
                auto independent = ocg::persistence::load(std::move(data), callbacks(host));
                source.reset();
                source = clone(*loaded, host);
                respond(*independent, action);
                advance(*independent);
                require(state(*independent) == state(*source),
                        "snapshot retained source ownership");
            }
        }
        require(host.errors.empty(), "script errors");
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
