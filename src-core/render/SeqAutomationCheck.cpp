/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// App-level automation commands both apps answer: where the show is, what is
// open, the controllers, and saving, rendering and turning output to the
// lights on or off (through the host, which does it the way its own UI does).
// They keep the names and reply fields of the desktop's original commands.

// getSequenceIssues: the Check Sequence results for the open sequence as data.

#include "SeqAutomationInternal.h"

#include "../diagnostics/CheckSequenceReport.h"
#include "../diagnostics/SequenceChecker.h"
#include "../media/MediaCompatibility.h"
#include "../models/ModelManager.h"
#include "../utils/ExternalHooks.h"
#include "../utils/FileUtils.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"
#include "SequenceData.h"
#include "SequenceElements.h"
#include "SequenceFile.h"
#include "xLightsShowContext.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace SeqAuto {

namespace {

using Issue = CheckSequenceReport::ReportIssue;

class AutomationCheckCallbacks : public SequenceCheckerCallbacks {
public:
    explicit AutomationCheckCallbacks(const ISeqAutomationHost& host) : _host(host) {}
    bool IsCheckOptionDisabled(const std::string& option) const override { return _host.IsCheckOptionDisabled(option); }
    std::string GetRenderCacheMode() const override { return _host.RenderCacheMode(); }
    std::string CheckVideoCompatibility(const std::string& path) override { return MediaCompatibility::CheckVideoFile(Resolve(path)); }
    std::string CheckAudioCompatibility(const std::string& path) override { return MediaCompatibility::CheckAudioFile(Resolve(path)); }

private:
    static std::string Resolve(const std::string& path) {
        std::string found = FileUtils::FixFile("", path);
        if (found.empty()) found = path;
        ObtainAccessToURL(found, false);
        return found;
    }
    const ISeqAutomationHost& _host;
};

const char* SeverityName(Issue::Type t) {
    switch (t) {
    case Issue::CRITICAL:
        return "error";
    case Issue::WARNING:
        return "warning";
    default:
        return "info";
    }
}

int SeverityRank(Issue::Type t) {
    return t == Issue::CRITICAL ? 2 : t == Issue::WARNING ? 1 : 0;
}

// The checks write their messages for a text log: indented, "ERR: " first.
std::string TidyMessage(const std::string& s) {
    size_t from = s.find_first_not_of(" \t\r\n");
    if (from == std::string::npos) return {};
    for (const char* prefix : { "INFO: ", "WARN: ", "ERR: " }) {
        const size_t len = strlen(prefix);
        if (s.compare(from, len, prefix) == 0) {
            from += len;
            break;
        }
    }
    return s.substr(from, s.find_last_not_of(" \t\r\n") + 1 - from);
}

// The effect an issue is about. The checks name only its model, not the
// submodel or strand row, and count layers from 1. Empty unless one fits.
EffectRef EffectOf(const std::vector<std::pair<std::string, Element*>>& rows, const Issue& issue) {
    EffectRef found;
    if (issue.modelName.empty() || issue.effectName.empty() || issue.startTimeMS < 0 || issue.layerIndex < 1) return found;
    for (const auto& [name, row] : rows) {
        // The row itself, or one below it: "model/...".
        const size_t len = issue.modelName.size();
        if (name.compare(0, len, issue.modelName) != 0 || (name.size() != len && name[len] != '/')) continue;
        if (issue.layerIndex > (int)row->GetEffectLayerCount()) continue;
        EffectLayer* layer = row->GetEffectLayer(issue.layerIndex - 1);
        for (Effect* e : layer->GetEffects()) {
            if (e->GetStartTimeMS() != issue.startTimeMS || e->GetEffectName() != issue.effectName) continue;
            if (found) return {};
            found = RefOf(e);
        }
    }
    return found;
}

SeqAutomationResult CmdGetSequenceIssues(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string severity = StringOr(args, "severity", "warning", err);
    const long long maxIssues = IntOr(args, "maxIssues", 200, err);
    const auto sections = GetStringList(args, "sections", err);
    const auto models = GetStringList(args, "models", err);
    if (!err.empty()) return BadArgs(err);
    int least = 0;
    if (severity == "error") {
        least = 2;
    } else if (severity == "warning") {
        least = 1;
    } else if (severity != "info") {
        return BadArgs("'severity' must be \"error\", \"warning\" or \"info\".");
    }
    if (maxIssues < 1 || maxIssues > 10000) return BadArgs("'maxIssues' must be 1 to 10000.");
    if (sections) {
        for (const auto& want : *sections) {
            const auto& all = CheckSequenceReport::REPORT_SECTIONS;
            if (std::none_of(all.begin(), all.end(), [&](const auto& s) { return s.id == want; })) {
                std::string list;
                for (const auto& s : all) list += (list.empty() ? "" : ", ") + s.id;
                return BadArgs("There is no section '" + want + "'. Sections: " + list + ".");
            }
        }
    }

    xLightsShowContext& show = host.Show();
    CheckSequenceReport report;
    for (const auto& section : CheckSequenceReport::REPORT_SECTIONS) report.AddSection(section);
    AutomationCheckCallbacks callbacks(host);
    SequenceChecker checker(Seq(host), show.AllModels, *show.GetOutputManager(), show.GetOpenSequenceFile(), show.GetShowDirectory(), &callbacks);
    checker.SetSequenceData(&show.GetSeqData());
    checker.RunFullCheck(report);

    struct Found {
        const CheckSequenceReport::ReportSection* section;
        const Issue* issue;
    };
    std::vector<Found> found;
    int errors = 0, warnings = 0, infos = 0;
    nlohmann::json off = nlohmann::json::array();
    for (const auto& section : report.GetSections()) {
        if (sections && std::find(sections->begin(), sections->end(), section.id) == sections->end()) continue;
        for (const auto& issue : section.issues) {
            if (issue.category == "checkdisabled") {
                off.push_back(TidyMessage(issue.message));
                continue;
            }
            if (models) {
                // An issue on a submodel or strand belongs to its model too.
                const std::string owner = issue.modelName.substr(0, issue.modelName.find('/'));
                if (std::none_of(models->begin(), models->end(), [&](const auto& m) { return m == issue.modelName || m == owner; })) continue;
            }
            const int rank = SeverityRank(issue.type);
            ++(rank == 2 ? errors : rank == 1 ? warnings : infos);
            if (rank >= least) found.push_back({ &section, &issue });
        }
    }
    // Errors first, so a cut-off list keeps what matters.
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return SeverityRank(a.issue->type) > SeverityRank(b.issue->type); });

    // With their full names, which each issue is compared with.
    std::vector<std::pair<std::string, Element*>> rows;
    for (Element* row : AllRows(host, true, false)) rows.emplace_back(row->GetFullName(), row);
    nlohmann::json issues = nlohmann::json::array();
    for (const auto& [section, issue] : found) {
        if ((long long)issues.size() >= maxIssues) break;
        nlohmann::json j = nlohmann::json::object();
        j["severity"] = SeverityName(issue->type);
        j["section"] = section->id;
        j["category"] = issue->category;
        j["message"] = TidyMessage(issue->message);
        if (!issue->modelName.empty()) j["model"] = issue->modelName;
        if (!issue->effectName.empty()) j["effect"] = issue->effectName;
        if (issue->startTimeMS >= 0) j["start"] = issue->startTimeMS;
        if (const EffectRef ref = EffectOf(rows, *issue)) {
            j["uid"] = UidString(ref.effect->GetUid());
            j["row"] = RowNameOf(ref);
            j["layer"] = ref.layerIndex;
        }
        issues.push_back(j);
    }
    nlohmann::json body = nlohmann::json::object();
    body["errors"] = errors;
    body["warnings"] = warnings;
    body["infos"] = infos;
    body["truncated"] = issues.size() < found.size();
    body["issues"] = issues;
    if (!off.empty()) body["checksOff"] = off;
    // Some checks look at the rendered channels.
    body["rendered"] = RenderIdle(host);
    return Ok(body);
}

} // namespace

void RegisterCheckCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getSequenceIssues",
                    "Check Sequence for the open sequence as it is now, unsaved changes included: the problems found, errors first, each "
                    "with its severity, section, category, message and, where it has them, the model, effect and start time (ms), plus the "
                    "effect's uid, row and layer for getEffect / editEffects. Changes nothing. Run it after a batch of edits and before saving. "
                    "Counts cover every severity. Some checks (such as DMX fire and fountain timing) read the rendered data: render first "
                    "(\"rendered\" says whether it was). The desktop's own Check Sequence report also covers the network, preferences and "
                    "drive speed; its checkSequence command writes that as a web page.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "severity":{"type":"string","enum":["error","warning","info"],"description":"The least serious to list (default warning)."},
                        "sections":{"type":"array","items":{"type":"string"},"description":"Only these sections: controllers, models, sequence, os."},
                        "models":{"type":"array","items":{"type":"string"},"description":"Only issues on these models (their submodels and strands included)."},
                        "maxIssues":{"type":"integer","description":"At most this many issues (1-10000, default 200); truncated says whether there were more."}}})"),
                    &CmdGetSequenceIssues, false, false, true });
}

} // namespace SeqAuto
