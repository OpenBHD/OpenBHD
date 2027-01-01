#include "actors.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace bhd;

static void verifyGpp(const std::filesystem::path &root, const std::string &stem) {
    for (auto archive : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
        try {
            auto mesh = member(root / archive, stem + ".3di");
            assert(mesh.size() >= 4 && mesh[0] == 'G' && mesh[1] == 'P' && mesh[2] == 'P');
            return;
        } catch (const std::runtime_error &) {
        }
    }
    throw std::runtime_error("Missing actor mesh " + stem);
}

int main(int argc, char **argv) {
    assert(actorModel(1696) == "esomal01" && actorModel(1697) == "esomal02");
    assert(actorModel(1711) == "csomal01" && actorModel(1712) == "csomal02");
    assert(actorModel(1550) == "croc" && actorModel(6001).empty());
    Mission probe;
    probe.actorStart = 1;
    probe.objects = {{1667, 3, 0, 0, 0, 0, ""}, {65535, 19, 0, 0, 0, 0, "newtag"}};
    auto unknown = actors(probe);
    assert(unknown.size() == 1 && unknown[0].ssn == 19 && unknown[0].tag == "newtag");
    assert(unknown[0].model.empty() && unknown[0].carrier == -1);
    // A nearby helicopter alone is insufficient. Reject missing orders,
    // ambiguous identities, another aircraft model and later boarding.
    Mission test;
    test.actorStart = 1;
    test.objects = {{1243, 90, 1, 2, 11, 0, ""}, {1744, 57, 2, 2, 8.5, 0, ""}};
    auto assigned = [&] { return initialCarrier(test, test.objects[1]); };
    assert(assigned() == -1);
    test.events.resize(1);
    auto &orders = test.events[0].actions;
    orders.push_back({0, 21, 31, 57, 90, -1, -1, 0});
    assert(assigned() == 90);
    test.objects[0].type = 1269;
    assert(assigned() == -1);
    test.objects[0].type = 1289;
    test.objects[1].x = 12;
    assert(assigned() == -1);
    test.objects[1].x = 2;
    test.objects[1].z = 5;
    assert(assigned() == -1);
    test.objects[1].z = 8.5;
    assert(assigned() == 90);
    orders.push_back({0, 21, 31, 57, 91, -1, -1, 0});
    assert(assigned() == -1);
    orders.pop_back();
    test.objects.push_back(test.objects[1]);
    assert(assigned() == -1);
    if (argc < 2)
        return 0;
    std::filesystem::path root = argv[1];
    std::set<int> types;
    std::set<std::string> models;
    size_t count = 0, aboard = 0, rappellers = 0;
    auto codes = catalog(root);
    for (auto &code : codes) {
        auto m = load(root, code);
        auto roster = actors(m);
        assert(roster.size() + m.actorStart == m.objects.size());
        std::set<int> seen;
        for (auto &a : roster) {
            auto &o = m.objects.at(a.object);
            assert(a.ssn == o.id && a.team == o.team && a.tag == o.model);
            assert(seen.insert(a.ssn).second);
            assert(!a.model.empty());
            if (models.insert(a.model).second)
                verifyGpp(root, a.model);
            types.insert(o.type);
            ++count;
            if (a.carrier < 0)
                continue;
            ++aboard;
            if (ropeCarrier(m, o) > 0) {
                ++rappellers;
                assert(a.carrier == ropeCarrier(m, o));
                auto aircraft = std::find_if(m.objects.begin(), m.objects.end(),
                                             [&](const auto &v) { return v.id == a.carrier; });
                assert(aircraft != m.objects.end() && ropeAircraft(aircraft->type));
            }
            if (code == "BH03" && a.ssn == 71)
                assert(a.carrier == 87 && a.model == "tenthmtn");
            if (code == "TS01" && a.ssn == 38)
                assert(a.carrier == 67 && a.model == "chosm1");
            if (code == "TS04" && a.ssn == 1033)
                assert(a.carrier == 58 && a.model == "cdlt04");
            Object moved = o;
            moved.x += 1;
            assert(initialCarrier(m, moved) == -1);
        }
    }
    bool expansion = std::filesystem::exists(root / "EXP1.PFF");
    assert(count == (expansion ? 4294 : 1816));
    assert(types.size() == (expansion ? 108 : 65));
    assert(rappellers == (expansion ? 38 : 28));
    if (expansion)
        assert(aboard == 145);
    std::cout << codes.size() << " missions, " << count << " actors, " << models.size()
              << " GPP meshes, " << aboard << " initial passengers\n";
}
