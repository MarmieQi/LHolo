#include "oreui/CaptureProtocol.h"
#include "structure/capture/CaptureActions.h"
#include "structure/capture/CaptureBounds.h"
#include "structure/capture/CaptureChunkLayout.h"
#include "structure/capture/client/ClientCaptureSession.h"
#include "structure/capture/local/LocalCaptureSession.h"
#include "structure/capture/CustomStructureIndices.h"
#include "nlohmann/json.hpp"
#include <cstdio>
#include <limits>
#include <thread>
#include "structure/capture/McstructureExporter.h"

// The action runner is tested against a fake world boundary. These tests do
// not read game memory or claim to validate StructureTemplate capture itself.
namespace lholo::structure::capture {
void processClientCapture() {}
void startClientCapture(Draft const&) {}
void resetClientCapture() {}
namespace {
Snapshot fake;
CaptureProgress fakeProgress;
CaptureProgress fakeLocalProgress;
int cancelCalls{};
int localCancelCalls{};
int localStarts{};
int localExports{};
int localResets{};
int exports{};
CustomStructure exportedCustom;
std::promise<bool> customWriteResult;
std::filesystem::path exportedPath;
std::thread::id exportThread;
}
CaptureProgress clientCaptureProgress() { return fakeProgress; }
std::shared_ptr<CaptureChunkOverlay const> clientCaptureChunkOverlay() { return {}; }
std::shared_ptr<CompoundTag const> readyClientCaptureNbt(std::uint64_t) { return {}; }
void cancelClientCapture() { ++cancelCalls; }
bool installLocalCapture() { return true; }
void uninstallLocalCapture() {}
bool localCaptureAvailable() { return true; }
void startLocalCapture(Draft const&) { ++localStarts; }
void saveLocalCapture(Draft const&, std::filesystem::path const& output) { ++localExports; exportedPath = output; }
void cancelLocalCapture() { ++localCancelCalls; }
void resetLocalCapture() { ++localResets; }
CaptureProgress localCaptureProgress() { return fakeLocalProgress; }
std::shared_ptr<CaptureChunkOverlay const> localCaptureChunkOverlay() { return {}; }
std::shared_ptr<CompoundTag const> readyLocalCaptureNbt(std::uint64_t) { return {}; }
Snapshot getSnapshot() { return fake; }
void updateDraft(Draft const& draft) { if (fake.draft != draft) { fake.draft = draft; ++fake.revision; } }
void setPointFromPlayer(PointSlot slot) {
    (slot == PointSlot::First ? fake.draft.first : fake.draft.second) = Point{1, 64, -2};
    ++fake.revision;
}
void clear() { fake.draft = {}; ++fake.revision; }
void saveClientCapture(Draft const&, std::filesystem::path const& output) {
    ++exports; exportedPath = output; exportThread = std::this_thread::get_id();
}
std::future<bool> startCustomMcstructureExport(CustomStructure const& draft, std::filesystem::path const& output) {
    customWriteResult = {};
    exportedCustom = draft;
    exportedPath = output;
    return customWriteResult.get_future();
}
}

int runCaptureActionsTests() {
    using namespace lholo::structure::capture;
    using lholo::oreui::parseCaptureIntent;
    using lholo::oreui::parseWorldSelectionIntent;
    int failures{};
    auto check = [&](bool value, char const* name) {
        if (!value) { ++failures; std::fprintf(stderr, "CaptureActionsTests: %s\n", name); }
    };
    check(captureChunkCoordinate(-17) == -2 && captureChunkCoordinate(-16) == -1
          && captureChunkCoordinate(-1) == -1 && captureChunkCoordinate(16) == 1,
          "capture splits negative bounds on world chunk boundaries");
    check(captureDestinationIndex(0, {2, 3, 5}, {1, 0, 2}, {4, 3, 8}) == 26
          && captureDestinationIndex(29, {2, 3, 5}, {1, 0, 2}, {4, 3, 8}) == 70,
          "edge chunk indices map to the same full-selection positions in both layers");
    {
        CaptureChunkGrid grid{{{-20, 60, -5}, {20, 62, 20}}, {41, 3, 26}};
        check(grid.total() == 12 && !grid.complete(), "chunk grid covers 4x3 chunks across origin");
        auto near = grid.candidatesNear(18, 17, 1);
        check(near.size() == 4
              && near[0].min.x == 16 && near[0].min.z == 16 && near[0].max.x == 20 && near[0].max.z == 20
              && near[0].partSize == std::array<int, 3>{5, 3, 5},
              "nearest chunk to player is scheduled first with clamped edge bounds");
        grid.markCaptured(near[0].id);
        check(grid.done == 1 && grid.candidatesNear(18, 17, 1).size() == 3, "captured chunk is skipped on next pass");
        auto nearest = grid.nearestPending(18, 17);
        check(nearest.has_value() && nearest->id != near[0].id && nearest->chunkX >= -2 && nearest->chunkX <= 1,
              "nearestPending selects closest uncaptured chunk across full selection");
        for (std::size_t id = 0; id < grid.total(); ++id) grid.markCaptured(id);
        check(grid.complete() && grid.candidatesNear(18, 17, 8).empty() && !grid.nearestPending(18, 17),
              "completed grid produces no further candidates");
    }
    fakeProgress = {}; fakeProgress.operation = 3; fakeProgress.done = 2; fakeProgress.total = 8; fakeProgress.active = true;
    fakeLocalProgress = {}; fakeLocalProgress.operation = 5; fakeLocalProgress.done = 4; fakeLocalProgress.total = 8;
    cancelCalls = 0; localCancelCalls = 0;
    cancelCapture();
    check(captureProgress().operation == 5 && captureProgress().done == 4 && cancelCalls == 1 && localCancelCalls == 1,
          "capture facade defaults to singleplayer progress and forwards cancel");
    auto const cancel = parseWorldSelectionIntent(R"({"action":"cancel"})");
    check(cancel && cancel->action == Action::Cancel, "world capture accepts cancellation without a draft");
    auto const reproduced = captureSize({{0, -60, 0}, {35, -44, 153}});
    check(reproduced == std::optional<std::array<int, 3>>{{36, 17, 154}}, "reported 94248-cell selection is accepted without arbitrary size cap");
    check(captureSize({{-20, -64, -30}, {-20, -64, -30}}) == std::optional<std::array<int, 3>>{{1, 1, 1}},
          "inclusive single cell at negative coordinates");
    check(!captureSize({{1,0,0}, {0,1,1}}), "reversed unnormalized extent is rejected");
    check(!captureSize({{std::numeric_limits<int>::min(), 0, 0}, {std::numeric_limits<int>::max(), 0, 0}}),
          "individually valid int32 coordinates cannot overflow native side-length arithmetic");
    check(!captureSize({{0,0,0}, {49999,49999,0}}), "format-1 dense index length overflow rejected");
    check(!captureSize({{0,0,0}, {std::numeric_limits<int>::max()-1, std::numeric_limits<int>::max()-1, std::numeric_limits<int>::max()-1}}),
          "volume validated before multiplying three large axes");
    nlohmann::json payload{
        {"id", 1}, {"revision", 0}, {"action", "apply"},
        {"draft", {{"first", {{"x", -12}, {"y", 63}, {"z", 8}}},
            {"second", {{"x", 2}, {"y", 64}, {"z", 10}}}, {"includeEntities", true}}}
    };
    auto request = parseWorldSelectionIntent(payload.dump());
    check(request && request->draft.first->x == -12 && request->draft.includeEntities, "valid typed draft");
    auto invalid = payload;
    invalid["draft"]["first"]["x"] = 1.5;
    check(!parseWorldSelectionIntent(invalid.dump()), "fraction rejected");
    invalid["draft"]["first"]["x"] = 4294967295ULL;
    check(!parseWorldSelectionIntent(invalid.dump()), "positive int32 overflow rejected");
    invalid["draft"]["first"]["x"] = 18446744073709551615ULL;
    check(!parseWorldSelectionIntent(invalid.dump()), "uint64 overflow cannot wrap into signed coordinate");
    invalid["draft"]["first"]["x"] = -2147483649LL;
    check(!parseWorldSelectionIntent(invalid.dump()), "negative int32 overflow rejected");
    invalid = payload; invalid["draft"]["first"]["x"] = "12";
    check(!parseWorldSelectionIntent(invalid.dump()), "coordinate string rejected");
    invalid = payload; invalid["draft"]["first"] = nullptr; invalid["action"] = "save"; invalid["mode"] = "client";
    check(!parseWorldSelectionIntent(invalid.dump()), "incomplete export rejected");
    invalid = payload; invalid["action"] = "other";
    check(!parseWorldSelectionIntent(invalid.dump()), "unknown action rejected");
    invalid = payload; invalid["id"] = 9007199254740992ULL;
    check(!parseWorldSelectionIntent(invalid.dump()), "unsafe JS request id rejected");
    check(!parseWorldSelectionIntent("{") && !parseWorldSelectionIntent(std::string(lholo::oreui::kWorldSelectionIntentMaxBytes + 1, ' ')),
          "malformed and oversized payloads rejected");
    auto exportPayload = payload;
    exportPayload["action"] = "save";
    exportPayload["mode"] = "client";
    check(parseWorldSelectionIntent(exportPayload.dump()).has_value(), "client save mode accepted");
    auto startPayload = exportPayload;
    startPayload["action"] = "start";
    auto start = parseWorldSelectionIntent(startPayload.dump());
    check(start && start->action == Action::Start && start->output.empty(),
          "client capture starts without a save path");
    exportPayload["mode"] = "singleplayer";
    auto spSave = parseWorldSelectionIntent(exportPayload.dump());
    check(spSave && spSave->action == Action::Save && spSave->draft.mode == CaptureMode::Singleplayer,
          "singleplayer export mode is accepted");
    auto mismatch = exportPayload;
    mismatch["draft"]["mode"] = "client";
    check(!parseWorldSelectionIntent(mismatch.dump()), "mismatched action mode and draft mode is rejected");
    check(!parseCaptureIntent(payload.dump()), "custom channel rejects world selection actions");
    resetActions();
    fake = {}; fake.worldAvailable = true;
    check(submitAction(*request), "apply queued");
    check(!submitAction(*request), "concurrent action rejected");
    processActions();
    check(fake.draft == request->draft && completedAction() == 1 && !actionPending(), "apply commits and acknowledges");
    request->action = Action::FirstFromPlayer; request->revision = fake.revision; request->id = 2;
    submitAction(*request); processActions();
    check(fake.draft.first == Point{1, 64, -2}, "player point uses native boundary");
    request->action = Action::Save; request->draft.mode = CaptureMode::Client; request->revision = fake.revision; request->id = 3;
    request->output = std::filesystem::path{L"D:\\导出\\结构.mcstructure"};
    submitAction(*request); processActions();
    check(exports == 1 && exportedPath == request->output, "export preserves selected Unicode output path");
    request->revision = fake.revision; request->id = 4;
    submitAction(*request); ++fake.revision; processActions();
    check(exports == 1 && completedAction() == 4, "selection/context revision change blocks stale export");
    request->revision = fake.revision; request->id = 5;
    submitAction(*request); fake.worldAvailable = false; processActions();
    check(exports == 1 && completedAction() == 5, "world exit blocks export");
    fake.worldAvailable = true;
    request->action = Action::Clear; request->revision = fake.revision; request->id = 6;
    submitAction(*request); processActions();
    check(!fake.draft.first && !fake.draft.second, "clear removes selection");
    request->action = Action::Save; request->revision = fake.revision; request->id = 7;
    submitAction(*request); resetActions(); processActions();
    check(exports == 1 && !actionPending(), "reset drops queued world action");
    request->revision = fake.revision; request->id = 8;
    bool submitted{};
    std::thread producer([&] { submitted = submitAction(*request); });
    producer.join();
    check(submitted && actionPending() && exports == 1, "foreign-thread producer only queues export data");
    auto const logicThread = std::this_thread::get_id();
    processActions();
    processActions();
    check(exports == 2 && exportThread == logicThread && completedAction() == 8 && !actionPending(),
          "queued export runs once on the consumer thread, never on the producer thread");
    request->action = Action::Start; request->draft.mode = CaptureMode::Singleplayer;
    request->revision = fake.revision; request->id = 9;
    localStarts = 0; localExports = 0;
    submitAction(*request); processActions();
    check(localStarts == 1 && captureProgress().operation == 5,
          "singleplayer start dispatches to local capture backend and progress facade");
    request->action = Action::Save; request->revision = fake.revision; request->id = 10;
    submitAction(*request); processActions();
    check(localExports == 1, "singleplayer save dispatches to local capture backend");
    localResets = 0;
    request->action = Action::Apply; request->draft.second->x += 1;
    request->revision = fake.revision; request->id = 11;
    submitAction(*request); processActions();
    check(localResets == 1, "editing selection points immediately invalidates stale capture progress");
    fake.draft.mode = CaptureMode::Client;
    nlohmann::json emptyPayload{{"id", 9}, {"action", "exportCustom"},
        {"size", {{"x", 32}, {"y", 16}, {"z", 24}}}, {"layers", nlohmann::json::array()}};
    auto empty = parseCaptureIntent(emptyPayload.dump());
    check(empty && empty->custom.size == std::array<int, 3>{32, 16, 24} && empty->custom.layers.empty(),
          "empty export reads dimensions without world draft");
    auto filledPayload = emptyPayload;
    filledPayload["layers"] = {
        {{"y", 5}, {"endY", 5}, {"block", "minecraft:glass"}},
        {{"y", 0}, {"endY", 4}, {"block", "minecraft:stone"}},
    };
    auto filled = parseCaptureIntent(filledPayload.dump());
    check(filled && filled->custom.layers == std::vector<CustomLayerFill>{{0, 4, "minecraft:stone"}, {5, 5, "minecraft:glass"}},
          "adjacent fills retain their block IDs and inclusive zero-based bounds");
    filledPayload["layers"][0]["y"] = 4;
    check(!parseCaptureIntent(filledPayload.dump()), "overlap at an endpoint is rejected");
    filledPayload["layers"][0]["y"] = 6;
    check(!parseCaptureIntent(filledPayload.dump()), "reversed layer range is rejected");
    filledPayload["layers"][0]["endY"] = 16;
    check(!parseCaptureIntent(filledPayload.dump()), "range ending outside the structure is rejected");
    std::vector<int> indices(16);
    CustomStructureIndices custom({{2, 4, 2}, {{1, 2, "minecraft:stone"}}});
    custom.fill(0, std::span(indices).first(5));
    custom.fill(5, std::span(indices).subspan(5));
    check(indices == std::vector<int>{0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0},
          "both endpoints fill their X/Z planes in Bedrock's order");
    emptyPayload["size"]["x"] = 0;
    check(!parseCaptureIntent(emptyPayload.dump()), "zero extent rejected");
    emptyPayload["size"] = {{"x", 512}, {"y", 512}, {"z", 641}};
    check(parseCaptureIntent(emptyPayload.dump()).has_value(), "export above 640 MiB");
    emptyPayload["size"] = {{"x", 1}, {"y", 2147483647}, {"z", 1}};
    check(parseCaptureIntent(emptyPayload.dump()).has_value(), "maximum NBT IntArray length");
    emptyPayload["size"] = {{"x", 65536}, {"y", 32768}, {"z", 1}};
    check(!parseCaptureIntent(emptyPayload.dump()), "NBT IntArray length overflow");
    if (filled) {
        fake.worldAvailable = false;
        auto const draftBefore = fake.draft;
        filled->output = request->output;
        submitAction(*filled);
        resetWorldActions();
        processActions();
        resetWorldActions();
        processActions();
        check(actionPending(true) && completedAction(true) != 9 && !submitAction(*filled),
              "control frames and world reset leave an unfinished custom save busy");
        request->id = filled->id;
        request->action = Action::Apply;
        request->revision = fake.revision;
        check(submitAction(*request), "world action can queue while custom export is running");
        processActions();
        check(completedAction() == filled->id && actionPending(true) && completedAction(true) != filled->id,
              "the same request ID on each channel keeps separate acknowledgements");
        customWriteResult.set_value(true);
        processActions();
        check(!actionPending(true) && completedAction(true) == 9 && customExportSucceeded() && exportedCustom.size == filled->custom.size
              && exportedCustom.layers == filled->custom.layers && exportedPath == filled->output && fake.draft == draftBefore,
              "custom export preserves layers independently of world state and the world draft");
        filled->id = 10;
        check(submitAction(*filled), "next export accepted after completion");
        processActions();
        customWriteResult.set_value(false);
        processActions();
        check(!actionPending(true) && completedAction(true) == 10 && !customExportSucceeded(),
              "worker failure acknowledged on the next control frame");
    }
    std::printf("CaptureActionsTests: %d failures\n", failures);
    return failures;
}
