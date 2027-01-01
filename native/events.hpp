#pragma once
#include "runtime.hpp"
#include "areas.hpp"
#include "lifecycle.hpp"
#include <map>
#include <functional>

namespace bhd {
// This interpreter owns its event table. The caller may discard the Mission.
// It represents a single local player. Unknown predicates cannot
// become true through negation. See the tested missing SSN cases in events.cpp.
class EventRuntime {
  public:
    // Optional read-only debugger probe. Scoped to one native simulation thread.
    struct Observer {
        virtual void predicate(size_t event, size_t index, bool matches) = 0;
        virtual void pending(size_t event, double due) = 0;
        virtual void fired(size_t event) = 0;
        virtual ~Observer() = default;
    };
    inline static thread_local Observer *observer = nullptr;
    enum class Result { Running, BlueWin, RedWin };
    // Optional compiler diagnostics indexed by original BMS event.
    struct Diagnostic {
        enum Kind { Accepted, Schedule, Trigger, Action, Dependency, Outcome } kind = Accepted;
        size_t index = 0;
    };
    explicit EventRuntime(const Mission &mission, std::vector<Diagnostic> *report = nullptr);
    // Commands use the original BMS object index and SSN. A zero route
    // leaves the current waypoint intact. Negative speeds mean unchanged.
    struct Command {
        size_t index;
        int id;
        bool vehicle;
        int route = 0, point = -1, patrol = -1, combat = -1;
        size_t destination = SIZE_MAX, teleport = SIZE_MAX;
        bool clearRoute = false;  // Explicit list zero in BMS or WAC
        int ropeCarrier = -1;     // 0 releases a rider after touchdown
        double partAnimation = 0; // signed duration in seconds
        int waypointZ = -1;
        enum Flight { None, Land, Takeoff, UnloadThenTakeoff } flight = None;
        bool emplace = false, walkToStart = false;
        int roster = 0;
        size_t action = 0;
    };
    struct Movement {
        const std::vector<Object> &objects;
        std::function<bool(size_t, int, int)> visited;
        std::function<bool(size_t)> dispatched{};
        std::function<bool(const std::vector<Command> &)> issue{};
        std::function<bool(int, int)> playerVisited{};
        std::function<bool(const Record &)> plantedIn{};
    };
    // Sight, selection and impact are distinct MED predicates. Player
    // contacts use SSN 10000 and the Blue Players group.
    enum class Contact { Seen, Targeted, Hit };
    void healthLoss(int ssn, int before, int after);
    void contact(Contact kind, int source, int target);
    void step(double dt, const Player &player, const Movement *movement = nullptr);

    // A saved event can already be latched while its delayed orders are pending.
    bool latched(size_t i) const {
        return triggered.at(i) || (ruleIndex.at(i) != SIZE_MAX && rules[ruleIndex[i]].pending);
    }
    // In a live scene, wait for the event clock instead of letting route
    // preview and patrol preview each evaluate a subset of the predicates.
    void manageOrders() { coordinated = true; }
    bool directs(size_t i) const {
        return coordinated && i < implemented.size() && implemented[i] && ordered[i];
    }
    // Borrowed from the active co-op session. Empty during solo play.
    std::vector<Player *> members;
    Lifecycle life;
    size_t fired = 0, unsupported = 0;
    bool hasTransfers = false;
    size_t rosterRevision = 0;
    // Older journals rejected the entire batch when a recipient was absent.
    bool hasVacantOrders = false;
    // Retail WAC event(0) occurs in TS03 and TS08. Keep original BMS
    // indices even when adjacent rules are empty or unsupported.
    std::vector<bool> triggered, implemented;
    std::string last;
    Result result = Result::Running;
    double awolSeconds = 0;
    bool waypointsVisible = true, groupZeroOn = true;
    std::array<bool, 8> completed{}, failed{}, visible{}, lossVisible{};
    // Requested AI parameters are state, not an AI or particle simulation.
    struct Group {
        int patrol = -1, combat = -1, minDistance = -1, maxDistance = -1;
    };
    std::map<int, Group> groups;
    std::map<int, int> variables;
    std::vector<Record> musicZones;
    std::vector<int> particleRequests, dialogueRequests, closingRequests;

  private:
    // One shared objective pickup for the campaign squad.
    struct Manual { size_t index; int id, group; };
    std::vector<Manual> manuals;
    int collectedGroup = 0;
    void collectManual(const Player &, const Movement &);
    std::map<int, int> lostHealth;
    struct Rule {
        Event event;
        size_t index;
        std::vector<Command> commands{};
        bool previewVehicleOnly = true;
        bool hasOr = false, done = false, pending = false;
        double due = 0, eligible = 0, delay = 0;
    };
    struct Encounter {
        Contact kind;
        int source, target;
    };
    std::vector<Encounter> contacts;
    std::map<int, int> groupOf;
    bool coordinated = false;
    std::vector<bool> ordered;
    std::vector<Record> areas;
    std::vector<Rule> rules;
    std::vector<size_t> ruleIndex;
    std::vector<double> firstTrigger;
    std::map<int, size_t> startupWrites;
    std::vector<bool> startupTimers;
    size_t batchSize = 0;
    double elapsed = 0;
    bool hasBoundary = false;
    const Record *area(int id) const;
    bool accepts(const Record &trigger, const Mission &mission) const;
    // Keep references to live simulation state scoped to a single step.
    Subjects subjects;
    void transfer(const Record &a);
    bool recipient(const Command &c, const Event &event) const;
    std::map<std::pair<int, int>, int> waypoints;
    bool matches(const Record &trigger, const Player &player, const Movement *movement) const;
    void apply(const Record &action);
};
} // namespace bhd
