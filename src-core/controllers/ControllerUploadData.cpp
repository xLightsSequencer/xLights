
/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <cassert>

#include "ControllerUploadData.h"
#include "../outputs/Output.h"
#include "../outputs/OutputManager.h"
#include "../models/ModelManager.h"
#include "../models/Model.h"
#include "../outputs/ControllerEthernet.h"
#include "../outputs/DDPOutput.h"
#include "ControllerCaps.h"
#include "UtilFunctions.h"
#include "../models/Pixels.h"

#include <algorithm>
#include <sstream>

#define NO_VALUE_INT -9999
#define NO_VALUE_STRING "unknown"

#include <spdlog/fmt/fmt.h>
#include <numeric>
#include <set>

#include <log.h>

#pragma region UDControllerPortModel

bool compare_modelsc(const UDControllerPortModel* first, const UDControllerPortModel* second) {
    if (first->GetSmartRemote() == second->GetSmartRemote()) {
        return first->GetStartChannel() < second->GetStartChannel();
    }
    return first->GetSmartRemote() < second->GetSmartRemote();
}

#pragma region Private Functions
bool UDControllerPortModel::ChannelsOnOutputs(const std::list<Output*>& outputs) const {

    int32_t lastChecked = GetOneBasedStartChannel() - 1;
    int32_t ll = lastChecked;
    while (lastChecked < GetOneBasedEndChannel()) {
        for (const auto& it : outputs) {
            if (lastChecked + 1 >= it->GetStartChannel() &&
                lastChecked + 1 <= it->GetEndChannel()) {
                lastChecked = it->GetEndChannel();
                break;
            }
        }

        if (ll == lastChecked) {
            return false;
        }
        ll = lastChecked;
    }
    return true;
}
#pragma endregion

#pragma region Constructors and Destructors
UDControllerPortModel::UDControllerPortModel(Model* m, Controller* controller, OutputManager* om, int string)
{
    _model = m;
    _string = string;
    _protocol = _model->GetControllerProtocol();
    _smartRemote = _model->GetSmartRemoteForString(string+1);
    _smartRemoteType = _model->GetSmartRemoteType();

    if (string == -1) {
        _startChannel = _model->GetNumberFromChannelString(_model->ModelStartChannel);
        _endChannel = _startChannel + _model->GetChanCount() - 1;
    }
    else {
        _startChannel = _model->GetStringStartChan(string) + 1;
        _endChannel = _startChannel + _model->NodesPerString(string) * _model->GetChanCountPerNode() - 1;
    }

    SetUniverse(controller, om);
}

void UDControllerPortModel::SetUniverse(Controller* controller, OutputManager* om)
{
    Output* o = nullptr;
    if (controller != nullptr) {
        o = controller->GetOutput(GetOneBasedStartChannel(), _universeStartChannel);
    }
    else {
        o = om->GetOutput(GetOneBasedStartChannel(), _universeStartChannel);
    }

    if (o == nullptr) {
        _universe = -1;
    }
    else {
        _universe = o->GetUniverse();
    }
}
#pragma endregion

#pragma region Getters and Setters
int UDControllerPortModel::GetChannelsPerPixel() const
{
    return _model->GetNodeChannelCount(_model->GetStringType());
}

int UDControllerPortModel::GetLightsPerNode() const
{
    return _model->GetLightsPerNode();
}

int UDControllerPortModel::GetDMXChannelOffset() const
{
    if (_model->GetCtrlConn().GetDMXChannel() > 0) {
        return _model->GetCtrlConn().GetDMXChannel();
    }
    return 1;
}

int UDControllerPortModel::GetBrightness(int currentBrightness) const
{
    if (pwmProperties.brightness == -1) {
        if (_model->GetCtrlConn().IsPropertySet(CtrlProps::BRIGHTNESS_ACTIVE)) {
            return _model->GetCtrlConn().GetBrightness();
        }
        return currentBrightness;
    }
    return pwmProperties.brightness;
}

int UDControllerPortModel::GetStartNullPixels(int currentStartNullPixels) const
{
    if (_model->GetCtrlConn().IsPropertySet(CtrlProps::START_NULLS_ACTIVE)) {
        return _model->GetCtrlConn().GetStartNulls();
    }
    return currentStartNullPixels;
}

int UDControllerPortModel::GetEndNullPixels(int currentEndNullPixels) const
{
    if (_model->GetCtrlConn().IsPropertySet(CtrlProps::END_NULLS_ACTIVE)) {
        return _model->GetCtrlConn().GetEndNulls();
    }
    return currentEndNullPixels;
}

char UDControllerPortModel::GetSmartRemoteLetter() const
{
    if (_smartRemote == 0) return ' ';
    if (_smartRemote < 100) return char('A' + _smartRemote - 1);
    return char('A' + _smartRemote - 100);
}

float UDControllerPortModel::GetAmps(int defaultBrightness) const
{
    return ((float)AMPS_PER_PIXEL * (float)INTROUNDUPDIV(Channels() * GetLightsPerNode(), GetChannelsPerPixel()) * GetBrightness(defaultBrightness)) / 100.0F;
}

int UDControllerPortModel::GetSmartTs(int currentSmartTs) const
{
    if (_model->GetCtrlConn().IsPropertySet(CtrlProps::TS_ACTIVE)) {
        return _model->GetCtrlConn().GetSmartTs();
    }
    return currentSmartTs;
}

float UDControllerPortModel::GetGamma(int currentGamma)  const
{
    if (pwmProperties.brightness == -1) {
        if (_model->GetCtrlConn().IsPropertySet(CtrlProps::GAMMA_ACTIVE)) {
            return _model->GetCtrlConn().GetGamma();
        }
        return currentGamma;
    }
    return pwmProperties.gamma;
}

std::string UDControllerPortModel::GetColourOrder(const std::string& currentColourOrder) const
{
    if (_model->GetCtrlConn().IsPropertySet(CtrlProps::COLOR_ORDER_ACTIVE)) {
        return _model->GetCtrlConn().GetColorOrder();
    }
    return currentColourOrder;
}

std::string UDControllerPortModel::GetDirection(const std::string& currentDirection) const
{
    if (_model->GetCtrlConn().IsPropertySet(CtrlProps::REVERSE_ACTIVE)) {
        return _model->GetCtrlConn().GetReverse() == 1 ? "Reverse" : "Forward";
    }
    return currentDirection;
}

int UDControllerPortModel::GetGroupCount(int currentGroupCount) const
{
    if (_model->GetCtrlConn().IsPropertySet(CtrlProps::GROUP_COUNT_ACTIVE)) {
        return _model->GetCtrlConn().GetGroupCount();
    }
    return currentGroupCount;
}

int UDControllerPortModel::GetZigZag(int currentZigZag) const
{
    if (_model->GetCtrlConn().IsPropertySet(CtrlProps::ZIG_ZAG_ACTIVE)) {
        return _model->GetCtrlConn().GetZigZag();
    }
    return currentZigZag;
}

std::string UDControllerPortModel::GetName() const {
    if (_string == -1 || !pwmProperties.label.empty()) {
        return _model->GetName();
    } else {
        return _model->GetName() + "-str-" + std::to_string(_string + 1);
    }
}
std::string UDControllerPortModel::GetLabel() const {
    if (pwmProperties.label.empty()) {
        return GetName();
    }
    return pwmProperties.label;
}


void UDControllerPortModel::Dump() const {

    

    if (_string == -1) {
        spdlog::debug("                Model {}. Controller Connection {}. Start Channel {}. End Channel {}. Channels {}. Pixels {}. Start Channel #{}:{}",
            _model->GetName(), _model->GetControllerConnectionRangeString(),
            _startChannel, _endChannel, Channels(),  INTROUNDUPDIV(Channels() , GetChannelsPerPixel()), GetUniverse(), GetUniverseStartChannel());
    } else {
        spdlog::debug("                Model {}. String {}. Controller Connection {}. Start Channel {}. End Channel {}.",
            _model->GetName(), _string + 1, _model->GetControllerConnectionRangeString(),
            _startChannel, _endChannel);
    }
}


// A controller can have several entries with the same IP address and UDController adds the strings of all of them, so their outputs count too
static std::list<Output*> GetOutputsWithSameIP(const Controller* controller) {

    std::list<Output*> outputs = controller->GetOutputs();
    // without an IP address of its own an entry can be any controller
    if (controller->GetIP().empty() || controller->GetIP() == "MULTICAST") return outputs;
    for (const auto& it : controller->GetOutputManager()->GetControllers()) {
        if (it != controller && it->IsActive() && it->GetColumn2Label() == controller->GetColumn2Label()) {
            auto const more = it->GetOutputs();
            outputs.insert(outputs.end(), more.begin(), more.end());
        }
    }
    return outputs;
}

bool UDControllerPortModel::Check(Controller* controller, const ControllerCaps* rules, std::string& res) const {

    bool success = true;
    if (!ChannelsOnOutputs(controller->GetOutputs()) && !ChannelsOnOutputs(GetOutputsWithSameIP(controller))) {
        res += fmt::format("WARN: Model {} uses channels not being sent to this controller.\n", _model->GetName());
    }
    if (_model->GetSmartRemote() + _model->GetSRMaxCascade() - 1 > rules->GetSmartRemoteCount()) {
        res += fmt::format("ERR: Model {} has invalid smart remote {:c} with cascade of {}.\n", _model->GetName(), _model->GetSmartRemoteLetter(), _model->GetSRMaxCascade());
        success = false;
    }
    if (rules->GetMaxStartNullPixels() >= 0 && GetStartNullPixels(-1) > rules->GetMaxStartNullPixels()) {
        res += fmt::format("ERR: Model {} has too many start NULL pixels : {}. Maximum {}.\n", _model->GetName(), GetStartNullPixels(-1), rules->GetMaxStartNullPixels());
        success = false;
    }
    if (rules->GetMaxEndNullPixels() >= 0 && GetEndNullPixels(-1) > rules->GetMaxEndNullPixels()) {
        res += fmt::format("ERR: Model {} has too many end NULL pixels : {}. Maximum {}.\n", _model->GetName(), GetEndNullPixels(-1), rules->GetMaxEndNullPixels());
        success = false;
    }
    if (rules->GetMaxGroupPixels() >= 0 && GetGroupCount(-1) > rules->GetMaxGroupPixels()) {
        res += fmt::format("ERR: Model {} has too many grouped pixels : {}. Maximum {}.\n", _model->GetName(), GetGroupCount(-1), rules->GetMaxGroupPixels());
        success = false;
    }
    if (rules->GetMinGroupPixels() >= 0 && GetGroupCount(999) < rules->GetMinGroupPixels()) {
        res += fmt::format("ERR: Model {} has too few grouped pixels : {}. Minimum {}.\n", _model->GetName(), GetGroupCount(999), rules->GetMinGroupPixels());
        success = false;
    }
    if (rules->GetMaxZigZagPixels() >= 0 && GetZigZag(-1) > rules->GetMaxZigZagPixels()) {
        res += fmt::format("ERR: Model {} has too many zig zagged pixels : {}. Maximum {}.\n", _model->GetName(), GetZigZag(-1), rules->GetMaxZigZagPixels());
        success = false;
    }
    return success;
}
#pragma endregion

#pragma endregion

#pragma region UDControllerPort

#pragma region Constructors and Destructors
UDControllerPort::~UDControllerPort() {
    while (_models.size() > 0) {
        delete _models.back();
        _models.pop_back();
    }
    for (auto* it : _overlapping) {
        delete it;
    }
    while (_virtualStrings.size() > 0) {
        delete _virtualStrings.front();
        _virtualStrings.pop_front();
    }
}
#pragma endregion

#pragma region Model Handling
UDControllerPortModel* UDControllerPort::GetFirstModel() const
{
    if (_models.size() == 0) {
        return nullptr;
    }
    UDControllerPortModel* first = _models.front();
    for (const auto& it : _models) {
        if (*it < *first) {
            first = it;
        }
    }
    return first;
}

UDControllerPortModel* UDControllerPort::GetFirstModel(int sr) const
{
    if (_models.size() == 0) {
        return nullptr;
    }
    UDControllerPortModel* first = nullptr;
    for (const auto& it : _models) {
        if (it->GetSmartRemote() == sr) {
            if (first == nullptr || *it < *first) {
                first = it;
            }
        }
    }
    return first;
}

UDControllerPortModel* UDControllerPort::GetLastModel() const
{
    if (_models.size() == 0) return nullptr;
    UDControllerPortModel* last = _models.front();
    for (const auto& it : _models) {
        if (it->GetEndChannel() > last->GetEndChannel()) {
            last = it;
        }
    }
    return last;
}

Model* UDControllerPort::GetModelAfter(Model* m) const
{
    // A multi-string model has an entry per string; skip its own repeats so callers
    // never get m back (they would chain m to itself or loop forever walking the port).
    bool takenext = false;
    for (const auto& it : _models) {
        if (takenext && it->GetModel() != m) return it->GetModel();
        if (it->GetModel() == m) takenext = true;
    }
    return nullptr;
}

Model* UDControllerPort::GetModelBefore(Model* m) const
{
    Model* last = nullptr;
    for (const auto& it : _models) {
        if (it->GetModel() == m) return last;
        last = it->GetModel();
    }
    return last;
}

UDControllerPortModel* UDControllerPort::GetModel(const std::string& modelName, int str) const
{
    for (const auto& it : _models)
    {
        if (it->GetModel()->GetName() == modelName && (it->GetString() == str || it->GetString() == -1)) return it;
    }
    return nullptr;
}

// the end of the chain of models that m shadows, or m itself
static std::string GetShadowRoot(const Model* m) {
    std::string root = m->GetName();
    std::set<std::string> seen;
    while (m != nullptr && m->IsShadowModel() && seen.insert(m->GetName()).second) {
        root = m->GetShadowModelFor();
        m = m->GetModelManager().GetModel(root);
    }
    return root;
}

// A shadow model shares the channels, and so usually the port, of its model on purpose
static void UnplugOverlapping(Model* remove, const Model* keep) {
    if ((remove->IsShadowModel() || keep->IsShadowModel()) && GetShadowRoot(remove) == GetShadowRoot(keep)) return;
    remove->SetControllerPort(0);
}

UDControllerPortModel * UDControllerPort::AddModel(Model* m, Controller* controller, OutputManager* om, int string, bool eliminateOverlaps) {

    
    assert(!ContainsModel(m, string));

    _om = om;

    UDControllerPortModel *nm = new UDControllerPortModel(m, controller, om, string);
    _models.push_back(nm);
    if (_protocol == "") {
        _protocol = m->GetControllerProtocol();
    }
    _models.sort(compare_modelsc);

    // now remove any overlapping models
    bool erased = true;
    while (erased) {
        erased = false;
        for (auto it = _models.begin(); it != _models.end(); ++it) {
            auto it2 = it;
            ++it2;

            for (; it2 != _models.end(); ++it2) {
                if ((*it2)->GetStartChannel() <= (*it)->GetEndChannel() &&
                    (*it)->GetSmartRemote() == (*it2)->GetSmartRemote()) {
                    // this model overlaps at least slightly
                    if ((*it2)->GetEndChannel() <= (*it)->GetEndChannel()) {
                        // it2 is totally inside it
                        spdlog::debug("CUD add model removed model {} as it totally overlaps with model {}",
                            (*it2)->GetName(),
                            (*it)->GetName()
                        );
                        if (eliminateOverlaps) UnplugOverlapping((*it2)->GetModel(), (*it)->GetModel());
                        _overlapping.push_back(*it2);
                        _models.erase(it2);
                        erased = true;
                    }
                    else if ((*it)->GetStartChannel() == (*it2)->GetStartChannel() &&
                             (*it2)->GetEndChannel() > (*it)->GetEndChannel() &&
                             (*it)->GetSmartRemote() == (*it2)->GetSmartRemote()) {
                        // i1 totally inside it2
                        spdlog::debug("CUD add model removed model {} as it totally overlaps with model {}",
                            (*it)->GetName(),
                            (*it2)->GetName()
                        );
                        if (eliminateOverlaps) UnplugOverlapping((*it)->GetModel(), (*it2)->GetModel());
                        _overlapping.push_back(*it);
                        _models.erase(it);
                        erased = true;
                    }
                    else if ((*it)->GetSmartRemote() == (*it2)->GetSmartRemote()) {
                        // so this is the difficult partial overlap case ... to prevent issues i will just erase model 2 and the user will need to fix it
                        spdlog::debug("CUD add model removed model {} as it PARTIALLY overlaps with model {}. This will cause issues but it cannot be handled by the upload.",
                            (*it2)->GetName(),
                            (*it)->GetName()
                        );
                        if (eliminateOverlaps) UnplugOverlapping((*it2)->GetModel(), (*it)->GetModel());
                        _overlapping.push_back(*it2);
                        _models.erase(it2);
                        erased = true;
                    }
                }
                if (erased) break; // iterators are invalid so need to break out
            }
            if (erased) break; // iterators are invalid so need to break out
        }
    }
    return nm;
}

bool UDControllerPort::ContainsModel(Model* m, int string) const {

    for (const auto& it : _models) {
        if (it->GetModel() == m && (string == it->GetString() || (string == 0 && it->GetString() == -1))) {
            return true;
        }
    }
    return false;
}

int UDControllerPort::CountEmptySmartRemotesBefore(int sr) const
{
    int count = 0;

    for (int s = 1; s < sr; ++s)
    {
        if (GetModelCount(s) == 0) ++count;
    }
    return count;
}

bool UDControllerPort::SetAllModelsToControllerName(const std::string& controllerName)
{
    bool changed = false;
    for (const auto& it : _models)
    {
        if (it->IsFirstModelString())
        {
            if (it->GetModel()->GetControllerName() != controllerName)
            {
                changed = true;
                it->GetModel()->SetControllerName(controllerName);
            }
        }
    }
    return changed;
}

// Set all ports to the valid first protocol
bool UDControllerPort::SetAllModelsToValidProtocols(const std::vector<std::string>& protocols, const std::string& force)
{
    if (protocols.size() == 0) return false;

    std::string p = force;
    bool changed = false;
    for (const auto& it : _models)
    {
        if (it->IsFirstModelString())
        {
            if (p == "") {
                std::string np = "";
                // this tries to find a protocol the controller can handle that is compatible
                if (GetType() == "PIXEL") {
                    np = ChooseBestControllerPixel(protocols, it->GetModel()->GetControllerProtocol());
                }
                else {
                    np = ChooseBestControllerSerial(protocols, it->GetModel()->GetControllerProtocol());
                }
                if (np == it->GetModel()->GetControllerProtocol()) {
                    p = it->GetModel()->GetControllerProtocol();
                }
                else
                {
                    changed = true;
                    if (p == "") {
                        if (np == "") {
                            it->GetModel()->SetControllerProtocol(protocols.front());
                        }
                        else {
                            it->GetModel()->SetControllerProtocol(np);
                        }
                        p = it->GetModel()->GetControllerProtocol();
                    }
                    else {
                        it->GetModel()->SetControllerProtocol(p);
                    }
                }
            }
            else
            {
                if (p != it->GetModel()->GetControllerProtocol())
                {
                    changed = true;
                    it->GetModel()->SetControllerProtocol(p);
                }
            }
        }
    }
    return changed;
}

bool UDControllerPort::ClearSmartRemoteOnAllModels()
{
    bool changed = false;
    for (const auto& it : _models)
    {
        it->GetModel()->SetSmartRemote(0);
    }
    return changed;
}

// This ensures none of the models on a port overlap ... they are all chained
// I am a bit concerned that using this stops you overlapping things ... but really if you are going to overlap things
// you shouldnt set the port as that is just going to cause grief.
bool UDControllerPort::EnsureAllModelsAreChained()
{
    

    bool changed = false;
    std::string last;
    int lastsr{ 0 };

    for (const auto& it : _models)
    {
        if (it->IsFirstModelString())
        {
            if (it->GetModel()->GetSmartRemote() != lastsr) {
                last = "";
            }
            lastsr = it->GetModel()->GetSmartRemote();

            if (last == "")
            {
                if (it->GetModel()->GetModelChain() != last)
                {
                    spdlog::debug("Model '{}' was chained to '{}' but fixed to chain to '{}'.", it->GetModel()->GetName(),
                        it->GetModel()->GetModelChain(), last);
                    changed = true;
                    it->GetModel()->SetModelChain(last);
                }
            }
            else
            {
                if (it->GetModel()->GetModelChain() != ">" + last)
                {
                    spdlog::debug("Model '{}' was chained to '{}' but fixed to chain to '{}'.", it->GetModel()->GetName(),
                        it->GetModel()->GetModelChain(), ">" + last);
                    changed = true;
                    it->GetModel()->SetModelChain(">" + last);
                }
            }
            last = it->GetModel()->GetName();
        }
    }
    return changed;
}
#pragma endregion

#pragma region Virtual String Handling
void UDControllerPort::CreateVirtualStrings(bool mergeSequential, bool overrideSingle ) {

    while (_virtualStrings.size() > 0) {
        delete _virtualStrings.front();
        _virtualStrings.pop_front();
    }

    int32_t lastEndChannel = -1000;
    UDVirtualString* current = nullptr;
    int curRemote = 0;
    for (const auto& it : _models) {
        bool first = false;
        int brightness = it->GetBrightness(NO_VALUE_INT);
        int startNullPixels = it->GetStartNullPixels(NO_VALUE_INT);
        int endNullPixels = it->GetEndNullPixels(NO_VALUE_INT);
        int smartRemote = it->GetSmartRemote();
        std::string reverse = it->GetDirection(NO_VALUE_STRING);
        std::string colourOrder = it->GetColourOrder(NO_VALUE_STRING);
        float gamma = it->GetGamma(NO_VALUE_INT);
        int groupCount = it->GetGroupCount(NO_VALUE_INT);
        int zigZag = it->GetZigZag(NO_VALUE_INT);
        int ts = it->GetSmartTs(NO_VALUE_INT);

        if (current == nullptr || !mergeSequential) {
            if (smartRemote != 0) {
                curRemote++;
                for (int sr = curRemote; sr < smartRemote; sr++) {
                    // we seem to have missed one so create a dummy
                    current = new UDVirtualString();
                    _virtualStrings.push_back(current);
                    curRemote++;
                    current->_endChannel = it->GetStartChannel() + 2;
                    current->_startChannel = it->GetStartChannel();
                    current->_description = "DUMMY";
                    current->_isDummy = true;
                    current->_protocol = it->GetProtocol();
                    current->_universe = it->GetUniverse();
                    current->_universeStartChannel = it->GetUniverseStartChannel();
                    current->_channelsPerPixel = GetChannelsPerPixel(it->GetProtocol());
                    current->_smartRemote = sr;
                    current->_smartRemoteType = it->GetSmartRemoteType();
                    current->_gammaSet = false;
                    current->_gamma = 0;
                    current->_startNullPixelsSet = false;
                    current->_startNullPixels = 0;
                    current->_endNullPixelsSet = false;
                    current->_endNullPixels = 0;
                    current->_brightnessSet = false;
                    current->_brightness = 0;
                    current->_groupCountSet = false;
                    current->_groupCount = 0;
                    current->_zigZagSet = false;
                    current->_zigZag = 0;
                    current->_reverseSet = false;
                    current->_reverse = "";
                    current->_colourOrderSet = false;
                    current->_colourOrder = "";
                    current->_tsSet = false;
                    current->_ts = 0;
                }
            }

            // this is automatically a new virtual string
            current = new UDVirtualString();
            _virtualStrings.push_back(current);
            first = true;
            lastEndChannel = it->GetEndChannel();
        }
        else {
            assert(current != nullptr);
            if ((brightness != NO_VALUE_INT && current->_brightness != brightness) ||
                (startNullPixels != NO_VALUE_INT) ||                                                    // we always create a new virtual string for models with start nulls
                (endNullPixels != NO_VALUE_INT || (endNullPixels == NO_VALUE_INT && current->_endNullPixels != 0)) || // we dont assume end nulls carries across automatically between props and we always create a new virtual string for models with end nulls
                (current->_smartRemote != smartRemote) ||
                (reverse == NO_VALUE_STRING && current->_reverse == "Reverse") ||
                (reverse != NO_VALUE_STRING && (current->_reverse != reverse || current->_reverse == "Reverse")) ||
                (colourOrder != NO_VALUE_STRING && current->_colourOrder != colourOrder) ||
                (gamma != NO_VALUE_INT && current->_gamma != gamma) ||
                (groupCount != NO_VALUE_INT && current->_groupCount != groupCount) ||
                (zigZag != NO_VALUE_INT || (zigZag == NO_VALUE_INT && current->_zigZag != 0)) || // we dont assume zigzag carries across automatically between props and we always create a new virtual string for models with zig zag set
                lastEndChannel + 1 != it->GetStartChannel()) {

                // smart remote has changed ... but did we miss one
                if (smartRemote != 0 && current->_smartRemote != smartRemote) {
                    for (int sr = current->_smartRemote + 1; sr < smartRemote; sr++) {
                        // we seem to have missed one so create a dummy
                        current = new UDVirtualString();
                        _virtualStrings.push_back(current);
                        current->_endChannel = it->GetStartChannel() + 2;
                        current->_startChannel = it->GetStartChannel();
                        current->_description = "DUMMY";
                        current->_isDummy = true;
                        current->_protocol = it->GetProtocol();
                        current->_universe = it->GetUniverse();
                        current->_universeStartChannel = it->GetUniverseStartChannel();
                        current->_channelsPerPixel = GetChannelsPerPixel(it->GetProtocol());
                        current->_smartRemote = sr;
                        current->_smartRemoteType = it->GetSmartRemoteType();
                        current->_gammaSet = false;
                        current->_gamma = 0;
                        current->_startNullPixelsSet = false;
                        current->_startNullPixels = 0;
                        current->_endNullPixelsSet = false;
                        current->_endNullPixels = 0;
                        current->_brightnessSet = false;
                        current->_brightness = 0;
                        current->_groupCountSet = false;
                        current->_groupCount = 0;
                        current->_zigZagSet = false;
                        current->_zigZag = 0;
                        current->_reverseSet = false;
                        current->_reverse = "";
                        current->_colourOrderSet = false;
                        current->_colourOrder = "";
                        current->_tsSet = false;
                        current->_ts = 0;
                    }
                }

                current = new UDVirtualString();
                _virtualStrings.push_back(current);
                first = true;
            }
            lastEndChannel = it->GetEndChannel();
        }

        assert(current != nullptr);
        current->_endChannel = it->GetEndChannel();
        current->_models.push_back(it);

        if (first) {
            current->_startChannel = it->GetStartChannel();
            current->_description = it->GetName();
            current->_protocol = it->GetProtocol();
            current->_universe = it->GetUniverse();
            current->_universeStartChannel = it->GetUniverseStartChannel();
            current->_channelsPerPixel = it->GetChannelsPerPixel();
            if (current->_channelsPerPixel == 1 && overrideSingle)
                current->_channelsPerPixel = GetChannelsPerPixel(it->GetProtocol()); // this happens if a channel block is dropped first on a port and we dont want that
            current->_smartRemote = it->GetSmartRemote();
            current->_smartRemoteType = it->GetSmartRemoteType();

            if (gamma == NO_VALUE_INT) {
                current->_gammaSet = false;
                current->_gamma = 0;
            }
            else {
                current->_gammaSet = true;
                current->_gamma = gamma;
            }
            if (startNullPixels == NO_VALUE_INT) {
                current->_startNullPixelsSet = false;
                current->_startNullPixels = 0;
            }
            else {
                current->_startNullPixelsSet = true;
                current->_startNullPixels = startNullPixels;
            }
            if (endNullPixels == NO_VALUE_INT) {
                current->_endNullPixelsSet = false;
                current->_endNullPixels = 0;
            }
            else {
                current->_endNullPixelsSet = true;
                current->_endNullPixels = endNullPixels;
            }
            if (brightness == NO_VALUE_INT) {
                current->_brightnessSet = false;
                current->_brightness = 0;
            }
            else {
                current->_brightnessSet = true;
                current->_brightness = brightness;
            }
            if (groupCount == NO_VALUE_INT) {
                current->_groupCountSet = false;
                current->_groupCount = 0;
            }
            else {
                current->_groupCountSet = true;
                current->_groupCount = groupCount;
            }
            if (zigZag == NO_VALUE_INT) {
                current->_zigZagSet = false;
                current->_zigZag = 0;
            } else {
                current->_zigZagSet = true;
                current->_zigZag = zigZag;
            }
            if (ts == NO_VALUE_INT) {
                current->_tsSet = false;
                current->_ts = 0;
            }
            else {
                current->_tsSet = true;
                current->_ts = ts;
            }
            if (reverse == NO_VALUE_STRING) {
                current->_reverseSet = false;
                current->_reverse = "";
            }
            else {
                current->_reverseSet = true;
                current->_reverse = reverse;
            }
            if (colourOrder == NO_VALUE_STRING) {
                current->_colourOrderSet = false;
                current->_colourOrder = "";
            }
            else {
                current->_colourOrderSet = true;
                current->_colourOrder = colourOrder;
            }
        }
    }

    int lastremote = 0;
    int count = 0;
    for (auto& vs : _virtualStrings) {
        if (vs->_smartRemote != lastremote) {
            count = 0;
        }
        vs->_index = count++;
        lastremote = vs->_smartRemote;
    }
}

int UDControllerPort::GetModelCount(int sr) const
{
    int count = 0;
    for (const auto& it : _virtualStrings)
    {
        if (it->_smartRemote == sr && !it->_isDummy)
            ++count;
    }
    return count;
}
#pragma endregion

#pragma region Getters and Setters
int32_t UDControllerPort::GetStartChannel() const {

    if (_models.size() == 0) {
        return -1;
    }
    else {
        if (_type == "Serial") {
            return GetFirstModel()->GetStartChannel() - GetFirstModel()->GetDMXChannelOffset() + 1;
        }
        else {
            return GetFirstModel()->GetOneBasedStartChannel();
        }
    }
}

bool UDControllerPort::SerialStartIsOnController(const Controller* c) const {
    if (_type != "Serial" || _models.empty() || c == nullptr) {
        return true;
    }
    return GetStartChannel() >= c->GetStartChannel();
}

int32_t UDControllerPort::GetEndChannel() const {

    if (_models.size() == 0) {
        return -1;
    }
    else {
        return GetLastModel()->GetOneBasedEndChannel();
    }
}

int32_t UDControllerPort::Channels() const {

    if (_virtualStrings.size() == 0) {
        if (_models.size() == 0) return 0;

        if (_separateUniverses || _packedStrings || AtLeastOneModelIsUsingSmartRemote()) {
            int c = 0;
            for (const auto& it : _models) {
                c += it->Channels();
            }
            return c;
        } else {
            return GetEndChannel() - GetStartChannel() + 1;
        }
    }
    else {
        int c = 0;
        for (const auto& it : _virtualStrings) {
            c += it->Channels();
        }
        return c;
    }
}

int32_t UDControllerPort::EffectiveChannels(std::string vendor) const {
    int c = 0;
    int groupCount = 1;
    for (const auto& it : _virtualStrings) {
        if (it->_groupCountSet) {
            c += it->Channels() * it->_groupCount;
            if (vendor == "Falcon")
                groupCount = it->_groupCount; // all subsequent models unless reset
        } else {
            if (groupCount > 1) {
                c += it->Channels() * groupCount;
            } else {
                c += it->Channels();
            }
        }
    }
    return c;
}

int UDControllerPort::GetUniverse() const {

    if (_models.size() == 0) {
        return -1;
    }
    else {
        if (_type == "Serial") {

            if (_om == nullptr) {
                assert(false);
                return -1;
            }

            // need to offset the first DMX channel
            auto abs = GetFirstModel()->GetStartChannel();
            abs = abs - GetFirstModel()->GetDMXChannelOffset() + 1;
            int32_t sc;
            Output* o = _om->GetOutput(abs, sc);
            if (o != nullptr) {
                return o->GetUniverse();
            }
            return -1;
        }
        else {
            return GetFirstModel()->GetUniverse();
        }
    }
}

int UDControllerPort::GetUniverseStartChannel() const {

    if (_models.size() == 0) {
        return -1;
    }
    else {
        if (_type == "Serial") {

            if (_om == nullptr) {
                assert(false);
                return -1;
            }

            // need to offset the first DMX channel
            auto abs = GetFirstModel()->GetStartChannel();
            abs = abs - GetFirstModel()->GetDMXChannelOffset() + 1;
            int32_t sc;
            Output* o = _om->GetOutput(abs, sc);
            if (o != nullptr) {
                return sc;
            }
            return -1;
        }
        else {
            return GetFirstModel()->GetUniverseStartChannel();
        }
    }
}

bool UDControllerPort::IsPixelProtocol() const {
    return ::IsPixelProtocol(_protocol);
}

float UDControllerPort::GetAmps(int defaultBrightness, int sr) const
{
    float amps = 0.0f;
    int currentBrightness = defaultBrightness;

    if (_type == "Pixel") {
        for (const auto& m : _models) {
            if (m->GetSmartRemote() == sr) {
                currentBrightness = m->GetBrightness(currentBrightness);
                amps += m->GetAmps(currentBrightness);
            }
        }
    }
    return amps;
}

float UDControllerPort::GetAmps(int defaultBrightness) const
{
    float amps = 0.0f;
    int currentBrightness = defaultBrightness;

    if (_type == "Pixel") {
        for (const auto& m : _models) {
            currentBrightness = m->GetBrightness(currentBrightness);
            amps += m->GetAmps(currentBrightness);
        }
    }
    return amps;
}

float UDControllerPort::GetAmps(UDControllerPortModel* upToModel, int defaultBrightness) const
{
    if (upToModel == nullptr) return 0.0f;

    if (_type == "Pixel") {
        int currentBrightness = defaultBrightness;
        int sr = upToModel->GetSmartRemote();
        for (const auto& m : _models) {
            if (m->GetSmartRemote() != sr) continue;
            currentBrightness = m->GetBrightness(currentBrightness);
            if (m == upToModel) {
                return m->GetAmps(currentBrightness);
            }
        }
    }
    return upToModel->GetAmps(defaultBrightness);
}

std::string UDControllerPort::GetPortName() const {

    if (_models.size() == 0) {
        return "";
    }
    else {
        return GetFirstModel()->GetName();
    }
}

bool UDControllerPort::AtLeastOneModelIsUsingSmartRemote() const
{
    for (const auto& it : _models) {
        if (it->GetSmartRemote() > 0) return true;
    }
    return false;
}

bool UDControllerPort::AtLeastOneModelIsNotUsingSmartRemote() const
{
    for (const auto& it : _models) {
        if (it->GetSmartRemote() == 0) return true;
    }
    return false;
}

bool UDControllerPort::AllSmartRemoteTypesSame() const
{
    if(_models.size() < 2) {
        return true;
    }
    
    for (const auto& it : _models) {
        if (it->GetSmartRemoteType() != _models.front()->GetSmartRemoteType()) {
            return false;
        }
    }
    return true;
}

bool UDControllerPort::AllSmartRemoteTypesSame(int smartRemote) const {
    std::string smType;

    for (const auto& it : _models) {
        if (it->GetSmartRemote() == smartRemote) {
            if (smType.empty()) {
                smType = it->GetSmartRemoteType();
            } else if (it->GetSmartRemoteType() != smType) {
                return false;
            }
        }
    }
    return true;
}

std::string UDControllerPort::GetSmartRemoteType(int smartRemote) const {

    for (const auto& it : _models) {
        if (it->GetSmartRemote() == smartRemote) {
            return it->GetSmartRemoteType();
        }
    }
    return "";
}

void UDControllerPort::Dump() const {

    

    spdlog::debug("            Port {}. Protocol {}. Valid {}. Invalid Reason '{}'. Channels {}. Pixels {}. Start #{}:{}.", _port, _protocol, toStr( _valid ), _invalidReason, Channels(),  INTROUNDUPDIV(Channels(), GetChannelsPerPixel(_protocol)), GetUniverse(), GetUniverseStartChannel());
    for (const auto& it : _models) {
        it->Dump();
    }
}

// the first and last channel of every model, or of each of its physical strings when they have their own start channels, in channel order
UDControllerPort::ChannelRanges UDControllerPort::GetUsedChannels(const ModelManager& models) {

    UDControllerPort::ChannelRanges used;
    for (const auto& it : models) {
        const Model* m = it.second;
        if (m->GetDisplayAs() == DisplayAsType::ModelGroup) continue;
        int const strings = m->GetNumPhysicalStrings();
        if (m->HasIndividualStartChannels() && strings > 1) {
            for (int i = 0; i < strings; i++) {
                // as the UDControllerPortModel constructor does
                int32_t const start = m->GetStringStartChan(i) + 1;
                used.emplace_back(start, start + m->NodesPerString(i) * m->GetChanCountPerNode() - 1);
            }
        } else {
            used.emplace_back(m->GetFirstChannel() + 1, m->GetLastChannel() + 1);
        }
    }
    std::sort(used.begin(), used.end());
    return used;
}

// true if models use every channel from first to last
bool UDControllerPort::AllChannelsUsed(const ChannelRanges& used, int32_t first, int32_t last) {

    for (const auto& it : used) {
        if (it.first > first) break;
        first = std::max(first, it.second + 1);
    }
    return first > last;
}

bool UDControllerPort::Check(Controller* c, bool pixel, const ControllerCaps* rules, std::string& res, ChannelRanges* usedChannels, std::set<std::string>* modelMessages) const {

    bool success = true;
    std::set<std::string> ownMessages;
    if (modelMessages == nullptr) modelMessages = &ownMessages;

    // protocols must be valid for these output types and controller
    if (pixel) {
        if (!rules->IsValidPixelProtocol(_protocol)) {
            res += fmt::format("ERR: Invalid protocol on pixel port {}: {}\n", _port, _protocol);
            success = false;
        }
        else {
            for (const auto& it : _models) {
                if (Lower(it->GetProtocol()) != Lower(_protocol)) {
                    // once per model: its other strings can be on other ports with the same protocol
                    if (modelMessages->insert("Mixed protocols " + Lower(_protocol) + " " + it->GetModel()->GetName()).second) {
                        res += fmt::format("ERR: Model {} on pixel port {} has protocol {} but port protocol has been set to {}. This is because you have mixed protocols on your models.\n", it->GetModel()->GetName(), _port, it->GetProtocol(), _protocol);
                    }
                    success = false;
                }
            }
        }

        // port must not have too many pixels on it
        // max channels is always expressed in terms of 3 channel pixels
        if (Channels() > rules->GetMaxPixelPortChannels()) {
            res += fmt::format("ERR: Pixel port {} has {} nodes allocated but maximum is {}.\n", _port, (int)Channels() / 3, rules->GetMaxPixelPortChannels() / 3);
            success = false;
        } else {
            if (rules->SupportsPixelPortGrouping() && rules->SupportsVirtualStrings()) {
                if (EffectiveChannels(rules->GetVendor()) > rules->GetMaxPixelPortChannels()) {
                    res += fmt::format("ERR: Pixel port {} has {} nodes allocated (as a result of grouping) but maximum is {}.\n", _port, (int)EffectiveChannels(rules->GetVendor()) / 3, rules->GetMaxPixelPortChannels() / 3);
                    success = false;
                }
            }
        }

        for (int i = 0; i < rules->GetSmartRemoteCount(); ++i) {
            if (!AllSmartRemoteTypesSame(i + 1)) {
                res += fmt::format("ERR: Pixel port {} has different types of smart remotes types for {}.\n", _port, std::string(1, 'A' + i));
                success = false;
            }
        }
    }
    else {
        if (!rules->IsValidSerialProtocol(_protocol)) {
            res += fmt::format("ERR: Invalid protocol on serial port {}: {}\n", _port, _protocol);
            success = false;
        }
        else {
            for (const auto& it : _models) {
                if (Lower(it->GetProtocol()) != Lower(_protocol)) {
                    res += fmt::format("ERR: Model {} on serial port {} has protocol {} but port protocol has been set to {}. This is because you have mixed protocols on your models.\n", it->GetName(), _port, it->GetProtocol(), _protocol);
                    success = false;
                }
            }
        }
        if (!SerialStartIsOnController(c)) {
            auto const* first = GetFirstModel();
            res += fmt::format("ERR: Serial port {} would start at channel {}, before the controller's first channel {}. Model {} is at DMX channel {} but its start channel is only {}.\n", _port, GetStartChannel(), c->GetStartChannel(), first->GetName(), first->GetDMXChannelOffset(), first->GetStartChannel());
            success = false;
        }
        if (IsLOREnhancedProtocol(_protocol)) {
            // Each LOR unit ID takes 510 channels of the port, so the port is
            // not limited to one DMX universe; the unit IDs are.  Two models
            // must not drive the same pixels of a unit.
            int32_t const portStart = GetStartChannel();
            std::map<int, std::vector<std::pair<int, std::string>>> used; // unit -> (pixel, model)
            for (const auto& it : _models) {
                auto const runs = it->GetModel()->GetLOREnhancedRuns(it->GetStartChannel() - portStart + 1);
                if (!runs.empty() && runs.back().unit > LOR_ENHANCED_MAX_UNIT) {
                    res += fmt::format("ERR: Model {} on serial port {} runs to LOR unit ID {}, past the last unit ID {}.\n", it->GetName(), _port, runs.back().unit, LOR_ENHANCED_MAX_UNIT);
                    success = false;
                }
                for (const auto& r : runs) {
                    for (int p = r.startPixel; p < r.startPixel + r.pixels; p++) {
                        used[r.unit].emplace_back(p, it->GetName());
                    }
                }
            }
            for (auto& [unit, pixels] : used) {
                std::sort(pixels.begin(), pixels.end());
                for (size_t i = 1; i < pixels.size(); i++) {
                    if (pixels[i].first == pixels[i - 1].first && pixels[i].second != pixels[i - 1].second) {
                        res += fmt::format("ERR: Models {} and {} on serial port {} both use pixel {} of LOR unit ID {}.\n", pixels[i - 1].second, pixels[i].second, _port, pixels[i].first, unit);
                        success = false;
                        break;
                    }
                }
            }
        } else if (Channels() > rules->GetMaxSerialPortChannels(_port)) {
            res += fmt::format("ERR: Serial port {} has {} channels allocated but maximum is {}.\n", _port, (int)Channels(), rules->GetMaxSerialPortChannels(_port));
            success = false;
        }
    }

    int32_t ch = -1;
    int lastSmartRemote = 0;
    ChannelRanges ownUsed;
    if (usedChannels == nullptr) usedChannels = &ownUsed;
    auto const usedByModels = [&](int32_t first, int32_t last) {
        if (usedChannels->empty()) {
            // looks at every node of the show, so only when there is a gap
            *usedChannels = GetUsedChannels(_models.front()->GetModel()->GetModelManager());
        }
        return AllChannelsUsed(*usedChannels, first, last);
    };
    for (const auto& it : _models) {
        if (ch == -1) ch = it->GetStartChannel() - 1;
        if (it->GetStartChannel() > ch + 1 && lastSmartRemote == it->GetSmartRemote()) {
            if (rules->SupportsUniversePerString() || rules->PixelPortsMustBeSequential()) {
                // we dont warn about packed gaps ... they are normal; a gap in sequential ports is an error of its own
            }
            else if (it->GetSmartRemote() == 0 && rules->IsValidSerialProtocol(_protocol)) {
                // we dont warn about serial gaps ... they are normal
            }
            else if (rules->SupportsVirtualStrings() && usedByModels(ch + 1, it->GetStartChannel() - 1)) {
                // strings on other ports use these channels ... virtual strings each have their own start channel so this is normal
            }
            else if (it->GetSmartRemote() == 0) {
                res += fmt::format("WARN: Gap in models on pixel port {} channel {} to {}.\n", _port, ch, it->GetStartChannel());
            }
            else {
                res += fmt::format("WARN: Gap in models on pixel port {} smart remote {:c} channel {} to {}.\n", _port, it->GetSmartRemoteLetter(), ch, it->GetStartChannel());
            }
        }
        lastSmartRemote = it->GetSmartRemote();
        ch = it->GetEndChannel();
    }

    for (const auto& it : _models) {
        // all models must be fully contained within the outputs on this controller
        std::string messages;
        success &= it->Check(c, rules, messages);
        // every string of a model gives the same messages
        std::istringstream lines(messages);
        std::string line;
        while (std::getline(lines, line)) {
            if (modelMessages->insert(line).second) res += line + "\n";
        }
    }

    return success;
}

std::vector<std::string> UDControllerPort::ExportAsCSV(ExportSettings::SETTINGS const& settings, float brightness) const
{
    std::vector<std::string> columns;
    std::string port = fmt::format("{} Port {}", _type, _port);
    if ((settings & ExportSettings::SETTINGS_PORT_ABSADDRESS) && GetStartChannel() != -1) {
        port += "(SC:" + std::to_string(GetStartChannel()) + ")";
    }
    if ((settings & ExportSettings::SETTINGS_PORT_UNIADDRESS) && GetUniverse() != -1) {
        port += "(UNI:#" + std::to_string(GetUniverse()) + ":" + std::to_string(GetUniverseStartChannel()) + ")";
    }
    if ((settings & ExportSettings::SETTINGS_PORT_CHANNELS) && Channels() != 0) {
        port += "(CHANS:" + std::to_string(Channels()) + ")";
    }
    if ((settings & ExportSettings::SETTINGS_PORT_PIXELS) && Channels() != 0 && _type != "Serial") {
        port += "(PIX:" + std::to_string( INTROUNDUPDIV(Channels(), GetChannelsPerPixel(GetProtocol()))) + ")";
    }
    if (settings & ExportSettings::SETTINGS_PORT_CURRENT && _type != "Serial" ) {
        port += fmt::format("(CUR:{:.2f}A)", GetAmps(brightness));
    }
    columns.push_back(port);

    bool const showNulls = (settings & ExportSettings::SETTINGS_MODEL_NULLS) && _type != "Serial";
    for (const auto& it : GetModels()) {
        // NULL cells carry the remote prefix too so the spreadsheet shades them with their model
        std::string remotePrefix;
        if (it->GetSmartRemote() > 0) {
            remotePrefix = fmt::format("Remote {}:", it->GetSmartRemoteLetter());
        }
        int const startNulls = showNulls ? it->GetStartNullPixels(0) : 0;
        int const endNulls = showNulls ? it->GetEndNullPixels(0) : 0;
        if (startNulls > 0) {
            columns.push_back(fmt::format("{}NULL Pixels:{}", remotePrefix, startNulls));
        }
        std::string model = remotePrefix;
        model += it->GetName();
        if ((settings & ExportSettings::SETTINGS_MODEL_DESCRIPTIONS) && it->GetModel()->description != "") {
            model += "(DESC:" + it->GetModel()->description + ")";
        }
        if (settings & ExportSettings::SETTINGS_MODEL_ABSADDRESS) {
            model += "(SC:" + std::to_string(it->GetStartChannel()) + ")";
        }
        if (settings & ExportSettings::SETTINGS_MODEL_UNIADDRESS) {
            model += "(UNI:#" + std::to_string(it->GetUniverse()) + ":" + std::to_string(it->GetUniverseStartChannel()) + ")";
        }
        if (settings & ExportSettings::SETTINGS_MODEL_CHANNELS) {
            model += "(CHANS:" + std::to_string(it->Channels()) + ")";
        }
        if (settings & ExportSettings::SETTINGS_MODEL_PIXELS && _type != "Serial") {
            model += "(PIX:" + std::to_string(it->Channels() / it->GetChannelsPerPixel()) + ")";
        }
        if (settings & ExportSettings::SETTINGS_MODEL_CURRENT && _type != "Serial") {
            model += fmt::format("(CUR:{:.2f}A)", it->GetAmps(brightness));
        }
        columns.push_back(model);
        if (endNulls > 0) {
            columns.push_back(fmt::format("{}NULL Pixels:{}", remotePrefix, endNulls));
        }
    }

    return columns;
}

int UDControllerPort::GetSmartRemoteCount() const
{
    int count = 0;
    for (const auto& it : _models)
    {
        count = std::max(count, it->GetSmartRemote());
    }
    return count;
}

std::string UDControllerPort::ExportAsJSON() const
{
    std::string json = "{\"port\":" + std::to_string(_port) + ",\"startchannel\":" + std::to_string(GetStartChannel()) +
    ",\"universe\":" + std::to_string(GetUniverse()) + ",\"universestartchannel\":" + std::to_string(GetUniverseStartChannel()) +
    ",\"channels\":" + std::to_string(Channels());

    if (Channels() != 0 && _type != "Serial") {
        json += ",\"pixels\":";
        json += std::to_string( INTROUNDUPDIV(Channels(), GetChannelsPerPixel(GetProtocol())));
    }
    
    json += ",\"models\":[";
    bool first {true};
    for (const auto& it : GetModels()) {
        if(!first) json += ",";
        json += "{\"name\":\"" + JSONSafe(it->GetName()) + "\"";
        if (it->GetSmartRemote() > 0) {
            json += ",\"smartremote\":\"" + std::string(1, it->GetSmartRemoteLetter()) + "\"";
        }
        json += ",\"description\":\"";
        auto desp = it->GetModel()->description;
        json += JSONSafe(desp);
        json += "\"";
        json += ",\"startchannel\":" + std::to_string(it->GetStartChannel());
        json += ",\"universe\":" + std::to_string(it->GetUniverse());
        json +=  ",\"universestartchannel\":" + std::to_string(it->GetUniverseStartChannel());
        json += ",\"channels\":" + std::to_string(it->Channels());
        
        if (_type != "Serial") {
            json += ",\"pixels\":" + std::to_string(it->Channels() / it->GetChannelsPerPixel());
        }
        json += "}";
        first = false;
    }
    json += "]}";
    return json;
}
#pragma endregion

#pragma endregion

#pragma region UDController

#pragma region Private Functions
bool UDController::ModelProcessed(Model* m, int string) {

    for (const auto& it : _pixelPorts) {
        if (it.second->ContainsModel(m, string)) {
            return true;
        }
    }
    for (const auto& it : _serialPorts) {
        if (it.second->ContainsModel(m, string)) {
            return true;
        }
    }
    for (const auto& it : _pwmPorts) {
        if (it.second->ContainsModel(m, string)) {
            return true;
        }
    }
    for (const auto& it : _virtualMatrixPorts) {
        if (it.second->ContainsModel(m, string)) {
            return true;
        }
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        if (it.second->ContainsModel(m, string)) {
            return true;
        }
    }
    return false;
}
#pragma endregion

#pragma region Constructors and Destructors
UDController::UDController(Controller* controller, OutputManager* om, ModelManager* mm, bool eliminateOverlaps) :
    _controller(controller), _outputManager(om), _modelManager(mm) {

    _ipAddress = _controller->GetColumn2Label();

    Rescan(eliminateOverlaps);
}

UDController::~UDController() {
    ClearPorts();
}
void UDController::ClearPorts() {
    for (const auto& it : _pixelPorts) {
        delete it.second;
    }
    _pixelPorts.clear();

    for (const auto& it : _serialPorts) {
        delete it.second;
    }
    _serialPorts.clear();
    
    for (const auto& it : _pwmPorts) {
        delete it.second;
    }
    _pwmPorts.clear();

    for (const auto& it : _virtualMatrixPorts) {
        delete it.second;
    }
    _virtualMatrixPorts.clear();

    for (const auto& it : _ledPanelMatrixPorts) {
        delete it.second;
    }
    _ledPanelMatrixPorts.clear();
}

void UDController::Rescan(bool eliminateOverlaps) {
    ClearPorts();

    for (const auto& it : *_modelManager) {
        if (!ModelProcessed(it.second, 1) && it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            int32_t modelstart = it.second->GetNumberFromChannelString(it.second->ModelStartChannel);
            int32_t modelend = modelstart + it.second->GetChanCount() - 1;
            if ((modelstart >= _controller->GetStartChannel() && modelstart <= _controller->GetEndChannel()) ||
                (modelend >= _controller->GetStartChannel() && modelend <= _controller->GetEndChannel())) {
                //spdlog::debug("Model {} start {} end {} found on controller {} output {} start {} end {}.",
                //    (const char *)it->first.c_str(), modelstart, modelend,
                //    (const char *)_ip.c_str(), node, currentcontrollerstartchannel, currentcontrollerendchannel);
                if (!it.second->IsControllerConnectionValid()) {
                    // only warn if we have not already warned
                    if (std::find(_noConnectionModels.begin(), _noConnectionModels.end(), it.second) == _noConnectionModels.end()) {
                        _noConnectionModels.push_back(it.second);
                    }
                } else {
                    // model uses channels in this universe
                    if (it.second->IsPixelProtocol()) {
                        int strings = it.second->GetNumPhysicalStrings();
                        if (strings == 1) {
                            int port = it.second->GetControllerPort(1);
                            GetControllerPixelPort(port)->AddModel(it.second, _controller, _outputManager, -1, eliminateOverlaps);
                        } else {
                            for (int i = 0; i < strings; i++) {
                                int port = it.second->GetControllerPort(i+1);
                                int32_t startChannel = it.second->GetStringStartChan(i) + 1;
                                int32_t sc;
                                Controller* c = _outputManager->GetController(startChannel, sc);
                                if (c != nullptr &&
                                    _controller->GetColumn2Label() == c->GetColumn2Label()) {
                                    GetControllerPixelPort(port)->AddModel(it.second, _controller, _outputManager, i, eliminateOverlaps);
                                }
                            }
                        }
                    } else if (it.second->IsVirtualMatrixProtocol()) {
                        int port = it.second->GetControllerPort(1);
                        GetControllerVirtualMatrixPort(port)->AddModel(it.second, _controller, _outputManager, -1, eliminateOverlaps);
                    } else if (it.second->IsLEDPanelMatrixProtocol()) {
                        int port = it.second->GetControllerPort(1);
                        GetControllerLEDPanelMatrixPort(port)->AddModel(it.second, _controller, _outputManager, -1, eliminateOverlaps);
                    } else if (it.second->IsSerialProtocol()) {
                        int port = it.second->GetControllerPort(1);
                        GetControllerSerialPort(port)->AddModel(it.second, _controller, _outputManager, -1, eliminateOverlaps);
                    } else if (it.second->IsPWMProtocol()) {
                        std::vector<PWMOutput> outputs = it.second->GetPWMOutputs();
                        int port = it.second->GetControllerPort(1);
                        int string = 0;
                        ControllerCaps* caps = _controller->GetControllerCaps();
                        int maxPWMPort = caps == nullptr ? 0 : caps->GetMaxPWMPort();
                        for (auto &o : outputs) {
                            if (port <= maxPWMPort) {
                                auto m = GetControllerPWMPort(port)->AddModel(it.second, _controller, _outputManager, string, eliminateOverlaps);
                                if (o.type == PWMOutput::Type::LED) {
                                    m->SetPWMLedPortProperties(_controller, _outputManager, o.label, o.brightness, o.gamma, o.startChannel, o.startChannel + o.channels - 1);
                                } else {
                                    m->SetPWMServoPortProperties(_controller, _outputManager, o.label, o.min_limit, o.max_limit,
                                                                 o.reverse, o.zeroStyle, o.dataType,
                                                                 o.startChannel, o.startChannel + o.channels - 1);
                                }
                            }
                            port++;
                            string++;
                            modelstart += o.channels;
                        }
                    }
                }
            }
        }
    }
    // Taken after the scan: unplugging overlapping models above edits them in
    // place but frees nothing, so the pointers just captured are still good.
    _modelGeneration = _modelManager->GetModelGeneration();
}

bool UDController::IsCurrent() const {
    return _modelManager->GetModelGeneration() == _modelGeneration;
}
#pragma endregion

#pragma region Port Handling
UDControllerPort* UDController::GetControllerPixelPort(int port) {
    for (const auto& it : _pixelPorts) {
        if (it.second->GetPort() == port) {
            return it.second;
        }
    }
    _pixelPorts[port] = new UDControllerPort("Pixel", port);
    return _pixelPorts[port];
}

int UDController::GetSmartRemoteCount(int port)
{
    int count = 0;
    int basePort = ((port - 1) / 4) * 4;
    for (int p = basePort; p < basePort + 4; ++p) {
        if (HasPixelPort(p + 1)) {
            auto pp = GetControllerPixelPort(p + 1);
            count = std::max(count, pp->GetSmartRemoteCount());
        }
    }
    return count;
}

UDControllerPort* UDController::GetControllerSerialPort(int port) {
    if (!HasSerialPort(port)) {
        _serialPorts[port] = new UDControllerPort("Serial", port);
    }
    return _serialPorts[port];
}
UDControllerPort* UDController::GetControllerPWMPort(int port) {
    if (!HasPWMPort(port)) {
        _pwmPorts[port] = new UDControllerPort("PWM", port);
    }
    return _pwmPorts[port];
}
UDControllerPort* UDController::GetControllerVirtualMatrixPort(int port) {
    if (_virtualMatrixPorts.find(port) == _virtualMatrixPorts.end()) {
        _virtualMatrixPorts[port] = new UDControllerPort("Virtual Matrix", port);
    }
    return _virtualMatrixPorts[port];
}
UDControllerPort* UDController::GetControllerLEDPanelMatrixPort(int port) {
    if (_ledPanelMatrixPorts.find(port) == _ledPanelMatrixPorts.end()) {
        _ledPanelMatrixPorts[port] = new UDControllerPort("LED Panel", port);
    }
    return _ledPanelMatrixPorts[port];
}

UDControllerPort* UDController::GetPortContainingModel(Model* model) const
{
    for (const auto& it : _pixelPorts) {
        if (it.second->ContainsModel(model, 0)) return it.second;
    }
    for (const auto& it : _serialPorts) {
        if (it.second->ContainsModel(model, 0)) return it.second;
    }
    for (const auto& it : _pwmPorts) {
        if (it.second->ContainsModel(model, 0)) return it.second;
    }
    for (const auto& it : _virtualMatrixPorts) {
        if (it.second->ContainsModel(model, 0)) return it.second;
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        if (it.second->ContainsModel(model, 0)) return it.second;
    }
    return nullptr;
}

UDControllerPortModel* UDController::GetControllerPortModel(const std::string& modelName, int str) const
{
    for (const auto& it : _pixelPorts) {
        auto m = it.second->GetModel(modelName, str);
        if (m != nullptr) return m;
    }
    for (const auto& it : _serialPorts) {
        auto m = it.second->GetModel(modelName, str);
        if (m != nullptr) return m;
    }
    for (const auto& it : _pwmPorts) {
        auto m = it.second->GetModel(modelName, str);
        if (m != nullptr) return m;
    }
    for (const auto& it : _virtualMatrixPorts) {
        auto m = it.second->GetModel(modelName, str);
        if (m != nullptr) return m;
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        auto m = it.second->GetModel(modelName, str);
        if (m != nullptr) return m;
    }
    return nullptr;
}
#pragma endregion

#pragma region Getters and Setters
int UDController::GetMaxSerialPort() const {

    int last = 0;
    for (const auto& it : _serialPorts) {
        if (it.second->GetPort() > last) {
            last = it.second->GetPort();
        }
    }
    return last;
}
int UDController::GetMaxPWMPort() const {

    int last = 0;
    for (const auto& it : _pwmPorts) {
        if (it.second->GetPort() > last) {
            last = it.second->GetPort();
        }
    }
    return last;
}
int UDController::GetMaxPixelPort() const {

    int last = 0;
    for (const auto& it : _pixelPorts) {
        if (it.second->GetPort() > last) {
            last = it.second->GetPort();
        }
    }
    return last;
}
int UDController::GetMaxLEDPanelMatrixPort() const {
    int last = 0;
    for (const auto& it : _ledPanelMatrixPorts) {
        if (it.second->GetPort() > last) {
            last = it.second->GetPort();
        }
    }
    return last;
}
int UDController::GetMaxVirtualMatrixPort() const {
    int last = 0;
    for (const auto& it : _virtualMatrixPorts) {
        if (it.second->GetPort() > last) {
            last = it.second->GetPort();
        }
    }
    return last;
}

void UDController::TagSmartRemotePorts()
{
    for (const auto& it : _pixelPorts) {
        if (it.second->AtLeastOneModelIsUsingSmartRemote()) {
            for (uint32_t i = ((it.first-1) / 4) * 4 + 1; i < (uint32_t)(((it.first-1) / 4) * 4 + 5); ++i) {
                GetControllerPixelPort(i)->TagSmartRemotePort();
            }
        }
    }
}

// Every port of the controller's own is listed, used or not.  Past those, only the ports
// models are on: an adapter port's number is not a count of the ports before it.
bool UDController::IsListedSerialPort(int port) const {
    ControllerCaps* caps = _controller != nullptr ? _controller->GetControllerCaps() : nullptr;
    if (caps == nullptr || port <= caps->GetMaxSerialPort()) {
        return true;
    }
    return HasSerialPort(port);
}

bool UDController::HasSerialPort(int port) const {
    for (const auto& it : _serialPorts) {
        if (it.second->GetPort() == port) {
            return true;
        }
    }
    return false;
}
bool UDController::HasPWMPort(int port) const {
    for (const auto& it : _pwmPorts) {
        if (it.second->GetPort() == port) {
            return true;
        }
    }
    return false;
}
bool UDController::HasLEDPanelMatrixPort(int port) const {
    for (const auto& it : _ledPanelMatrixPorts) {
        if (it.second->GetPort() == port) {
            return true;
        }
    }
    return false;
}bool UDController::HasVirtualMatrixPort(int port) const {
    for (const auto& it : _virtualMatrixPorts) {
        if (it.second->GetPort() == port) {
            return true;
        }
    }
    return false;
}
int UDController::GetMaxPixelPortChannels() const
{
    int res = 0;

    for (const auto& it : _pixelPorts) {
        res = std::max(res, it.second->Channels());
    }
    return res;
}

Model* UDController::GetModelAfter(Model* m) const
{
    for (const auto& it : _pixelPorts) {
        auto mm = it.second->GetModelAfter(m);
        if (mm != nullptr) return mm;
    }
    for (const auto& it : _serialPorts) {
        auto mm = it.second->GetModelAfter(m);
        if (mm != nullptr) return mm;
    }
    for (const auto& it : _pwmPorts) {
        auto mm = it.second->GetModelAfter(m);
        if (mm != nullptr) return mm;
    }
    for (const auto& it : _virtualMatrixPorts) {
        auto mm = it.second->GetModelAfter(m);
        if (mm != nullptr) return mm;
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        auto mm = it.second->GetModelAfter(m);
        if (mm != nullptr) return mm;
    }
    return nullptr;
}

bool UDController::HasModels() const
{
    for (const auto& it : _pixelPorts) {
        if (it.second->GetFirstModel() != nullptr) {
            return true;
        }
    }
    for (const auto& it : _serialPorts) {
        if (it.second->GetFirstModel() != nullptr) {
            return true;
        }
    }
    for (const auto& it : _pwmPorts) {
        if (it.second->GetFirstModel() != nullptr) {
            return true;
        }
    }
    for (const auto& it : _virtualMatrixPorts) {
        if (it.second->GetFirstModel() != nullptr) {
            return true;
        }
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        if (it.second->GetFirstModel() != nullptr) {
            return true;
        }
    }

    return false;
}

bool UDController::SetAllModelsToControllerName(const std::string& controllerName)
{
    bool changed = false;
    for (const auto& it : _pixelPorts) {
        changed |= it.second->SetAllModelsToControllerName(controllerName);
        changed |= it.second->EnsureAllModelsAreChained();
    }

    for (const auto& it : _serialPorts) {
        changed |= it.second->SetAllModelsToControllerName(controllerName);
        // we dont chain serial models
        //changed |= it.second->EnsureAllModelsAreChained();
    }
    for (const auto& it : _pwmPorts) {
        changed |= it.second->SetAllModelsToControllerName(controllerName);
        // we dont chain serial models
        //changed |= it.second->EnsureAllModelsAreChained();
    }
    for (const auto& it : _virtualMatrixPorts) {
        changed |= it.second->SetAllModelsToControllerName(controllerName);
        //changed |= it.second->EnsureAllModelsAreChained();
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        changed |= it.second->SetAllModelsToControllerName(controllerName);
        //changed |= it.second->EnsureAllModelsAreChained();
    }

    return changed;
}

bool UDController::SetAllModelsToValidProtocols(const std::vector<std::string>& pixelProtocols, const std::vector<std::string>& serialProtocols, bool allsame)
{
    std::string force;
    bool changed = false;
    for (const auto& it : _pixelPorts) {
        changed |= it.second->SetAllModelsToValidProtocols(pixelProtocols, force);
        if (allsame && force == "" && it.second->GetFirstModel() != nullptr) {
            force = it.second->GetFirstModel()->GetModel()->GetControllerProtocol();
        }
    }

    force = "";
    for (const auto& it : _serialPorts) {
        changed |= it.second->SetAllModelsToValidProtocols(serialProtocols, force);
        if (allsame && force == "" && it.second->GetFirstModel() != nullptr) {
            force = it.second->GetFirstModel()->GetModel()->GetControllerProtocol();
        }
    }
    force = "";
    for (const auto& it : _pwmPorts) {
        changed |= it.second->SetAllModelsToValidProtocols({"PWM"}, force);
        if (allsame && force == "" && it.second->GetFirstModel() != nullptr) {
            force = it.second->GetFirstModel()->GetModel()->GetControllerProtocol();
        }
    }

    force = "";
    for (const auto& it : _virtualMatrixPorts) {
        std::vector<std::string> vmProtocol = { "Virtual Matrix" };
        changed |= it.second->SetAllModelsToValidProtocols(vmProtocol, force);
        if (allsame && force == "" && it.second->GetFirstModel() != nullptr) {
            force = it.second->GetFirstModel()->GetModel()->GetControllerProtocol();
        }
    }
    // Deliberately not subject to allsame: that asks whether the pixel ports can mix chip
    // protocols, which says nothing about panel matrices.  A controller can drive a cape
    // matrix and a ColorLight matrix at once, so each panel port keeps its own family.
    for (const auto& it : _ledPanelMatrixPorts) {
        std::vector<std::string> vmProtocol = GetAllLEDPanelMatrixProtocols();
        changed |= it.second->SetAllModelsToValidProtocols(vmProtocol, "");
    }

    return changed;
}

bool UDController::ClearSmartRemoteOnAllModels()
{
    bool changed = false;
    for (const auto& it : _pixelPorts) {
        changed |= it.second->ClearSmartRemoteOnAllModels();
    }
    for (const auto& it : _serialPorts) {
        changed |= it.second->ClearSmartRemoteOnAllModels();
    }
    for (const auto& it : _pwmPorts) {
        changed |= it.second->ClearSmartRemoteOnAllModels();
    }
    for (const auto& it : _virtualMatrixPorts) {
        changed |= it.second->ClearSmartRemoteOnAllModels();
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        changed |= it.second->ClearSmartRemoteOnAllModels();
    }
    return changed;
}

bool UDController::HasPixelPort(int port) const {

    for (const auto& it : _pixelPorts) {
        if (it.second->GetPort() == port) {
            return true;
        }
    }
    return false;
}

bool UDController::IsValid() const {

    for (const auto& it : _pixelPorts) {
        if (!it.second->IsValid()) return false;
    }
    for (const auto& it : _serialPorts) {
        if (!it.second->IsValid()) return false;
    }
    for (const auto& it : _pwmPorts) {
        if (!it.second->IsValid()) return false;
    }
    for (const auto& it : _virtualMatrixPorts) {
        if (!it.second->IsValid()) return false;
    }
    for (const auto& it : _ledPanelMatrixPorts) {
        if (!it.second->IsValid()) return false;
    }
    return true;
}

void UDController::Dump() const {

    

    spdlog::debug("UDController Dump");

    spdlog::debug("   IP Address {}.", UrlForLog(_ipAddress));
    if (_hostName != "" && _hostName != _ipAddress) {
        spdlog::debug("   HostName {}.", UrlForLog(_hostName));
    }
    spdlog::debug("   Outputs:");
    auto outputs = _controller->GetOutputs();
    for (const auto& it : outputs) {
        spdlog::debug("        {}", it->GetLongDescription().c_str());
    }
    spdlog::debug("   Pixel Ports {}. Maximum port Number {}.", (int)_pixelPorts.size(), GetMaxPixelPort());
    for (const auto& it : _pixelPorts) {
        it.second->Dump();
    }
    spdlog::debug("   Serial Ports {}. Maximum port Number {}.", (int)_serialPorts.size(), GetMaxSerialPort());
    for (const auto& it : _serialPorts) {
        it.second->Dump();
    }
    spdlog::debug("   PWM Ports {}. Maximum port Number {}.", (int)_pwmPorts.size(), GetMaxPWMPort());
    for (const auto& it : _pwmPorts) {
        it.second->Dump();
    }
    spdlog::debug("   Virtual Matrices {}.", (int)_virtualMatrixPorts.size());
    for (const auto& it : _virtualMatrixPorts) {
        it.second->Dump();
    }
    spdlog::debug("   LED Panel Matrices {}.", (int)_ledPanelMatrixPorts.size());
    for (const auto& it : _ledPanelMatrixPorts) {
        it.second->Dump();
    }
}

bool UDController::IsError(const std::string& check)
{
    return Contains(check, "ERR:");
}

// The controller takes the ports' pixels as one stream and can't tell where a port starts, so a pixel
// is only in the right place when the channels run on from port to port and from model to model.
bool UDController::CheckPixelPortsAreSequential(std::string& res) const {

    bool success = true;

    std::map<int, std::vector<const UDControllerPortModel*>> ports;
    std::map<std::string, const Model*> models;
    for (const auto& [port, p] : _pixelPorts) {
        auto& onPort = ports[port];
        for (const auto* m : p->GetModels()) onPort.push_back(m);
        for (const auto* m : p->GetOverlappingModels()) onPort.push_back(m);
        for (const auto* m : onPort) models[m->GetModel()->GetName()] = m->GetModel();
    }

    // a shadow model is on the channels of its model on purpose, so it isn't a row of its own
    std::map<const Model*, const Model*> shadows;
    std::map<std::string, const Model*> shadowed = models;
    for (const auto& [name, m] : models) {
        if (!m->IsShadowModel()) continue;
        const Model* other = shadowed.try_emplace(m->GetShadowModelFor(), m).first->second;
        for (auto it = shadows.find(other); it != shadows.end(); it = shadows.find(other)) other = it->second;
        if (other != m && m->GetFirstChannel() <= other->GetLastChannel() && other->GetFirstChannel() <= m->GetLastChannel()) {
            shadows[m] = other;
        }
    }

    // A port can be in the list without a model on it. One with only shadow models is a row when they carry on
    // down the matrix, e.g. a matrix on one string whose shadow has a port for each row.
    std::string empty;
    int emptyPorts = 0;
    int previous = 0;
    bool onlyShadows = false;
    int32_t lastStart = -1;
    for (const auto& [port, onPort] : ports) {
        if (port < 1 || onPort.empty()) continue;
        int32_t start = -1;
        bool ownModel = false;
        for (const auto* m : onPort) {
            start = std::max(start, m->GetStartChannel());
            ownModel |= !shadows.contains(m->GetModel());
        }
        if (!ownModel && start <= lastStart) {
            onlyShadows = true;
            continue;
        }
        lastStart = std::max(lastStart, start);
        if (const int count = port - previous - 1; count > 0) {
            if (!empty.empty()) empty += ", ";
            empty += count == 1 ? std::to_string(port - 1) : fmt::format("{}-{}", previous + 1, port - 1);
            emptyPorts += count;
        }
        previous = port;
    }
    if (emptyPorts > 0) {
        res += fmt::format("ERR: Pixel port{} {} {} no model, but a later port has one. This controller shows the ports as rows with no gaps, so the later rows would move up. Change the models' ports so none is empty, or put a model on the empty rows.{}\n",
                           emptyPorts == 1 ? "" : "s", empty, emptyPorts == 1 ? "has" : "have",
                           onlyShadows ? " A shadow model has no rows of its own; put it on the ports of its model." : "");
        success = false;
    }

    for (auto& [port, onPort] : ports) {
        std::erase_if(onPort, [&](const auto* m) { return shadows.contains(m->GetModel()); });
        std::sort(onPort.begin(), onPort.end(), [](const auto* a, const auto* b) {
            return a->GetStartChannel() != b->GetStartChannel() ? a->GetStartChannel() < b->GetStartChannel() : a->GetName() < b->GetName();
        });
    }

    // auto layout goes by protocol before port, see ModelManager::ReworkStartChannel
    constexpr const char* SAME_PROTOCOL = "Give all the models on the controller the same pixel protocol.";
    auto sortKey = [](const UDControllerPortModel* m) { return Lower(m->GetProtocol()) + ":"; };

    bool mixedUp = false;
    std::set<std::pair<const Model*, const Model*>> reported; // two matrices are on many ports together: report them once
    for (const auto& [port, onPort] : ports) {
        const UDControllerPortModel* before = nullptr;
        for (const auto* m : onPort) {
            if (before != nullptr && m->GetStartChannel() != before->GetEndChannel() + 1) {
                mixedUp = true;
                const Model* a = before->GetModel();
                const Model* b = m->GetModel();
                // one model twice on a port is on smart remotes, which is reported already
                if (a != b && reported.insert(std::minmax(a, b)).second) {
                    const bool overlap = m->GetStartChannel() <= before->GetEndChannel();
                    // only the last string of one model and the first of the next can follow each other
                    const bool canFollow = (before->GetString() == -1 || before->GetString() == a->GetNumPhysicalStrings() - 1) && m->IsFirstModelString();
                    std::string advice;
                    if (canFollow && !_controller->IsAutoLayout()) {
                        advice = "Set the start channels so each model follows the one before it.";
                    } else if (_controller->IsAutoLayout() && sortKey(before) != sortKey(m)) {
                        advice = SAME_PROTOCOL;
                    } else {
                        advice = fmt::format("Put {} on ports of its own after the other models. If they are side by side, use one model as wide as both. All rows need the same number of pixels.", b->GetName());
                    }
                    res += fmt::format("ERR: Pixel port {} has models {} and {}, but {}. This controller takes the pixels row by row, so the picture would be mixed up. {}\n",
                                       port, a->GetName(), b->GetName(), overlap ? "they share channels" : "their channels don't follow each other", advice);
                }
            }
            if (before == nullptr || m->GetEndChannel() > before->GetEndChannel()) before = m;
        }
    }
    if (mixedUp) return false; // the ports don't follow each other either, for the same reason

    std::vector<std::string> protocols; // from port to port
    for (const auto& [port, onPort] : ports) {
        if (!onPort.empty()) protocols.push_back(sortKey(onPort.front()));
    }

    int32_t const first = _controller->GetStartChannel();
    int32_t expected = first;
    for (const auto& [port, onPort] : ports) {
        if (onPort.empty()) continue;
        const auto* m = onPort.front();
        if (m->GetStartChannel() != expected) {
            std::string advice = "Turn on Auto Layout Models for the controller, or change the model's start channel.";
            if (_controller->IsAutoLayout()) {
                advice = !std::is_sorted(protocols.begin(), protocols.end()) ? SAME_PROTOCOL : fmt::format("Take models that aren't rows of the matrix off the controller, and check that the strings of {} are in the order of their ports.", m->GetModel()->GetName());
            }
            res += fmt::format("ERR: Pixel port {} (model {}) starts at channel {} of the controller but has to start at {}, {}. This controller takes the pixels row by row. {}\n",
                               port, m->GetModel()->GetName(), m->GetStartChannel() - first + 1, expected - first + 1,
                               expected == first ? "its first channel" : "right after the port before it", advice);
            return false; // the ports after it are off by the same amount
        }
        expected = onPort.back()->GetEndChannel() + 1;
    }

    // The width set in the controller isn't known, but it is the same for every row. A model with one string can have
    // the whole matrix on it, so its row length isn't known either.
    const Model* rowModel = nullptr;
    int32_t rowLength = 0;
    for (const auto& [port, onPort] : ports) {
        for (const auto* m : onPort) {
            const Model* model = m->GetModel();
            const int strings = model->GetNumPhysicalStrings();
            if (strings < 2) continue;
            const int32_t length = m->Channels() / std::max(1, model->GetNumStrands() / strings);
            if (rowModel == nullptr) {
                rowModel = model;
                rowLength = length;
            } else if (length != rowLength) {
                res += fmt::format("WARN: The rows of the matrix have different lengths: {} channels in model {} but {} in model {} (pixel port {}). This controller needs the same number of pixels in every row, or the picture would be mixed up.\n",
                                   rowLength, rowModel->GetName(), length, model->GetName(), port);
                return success;
            }
        }
    }

    return success;
}

bool UDController::Check(const ControllerCaps* rules, std::string& res) {

    if (rules == nullptr) {
        res += "No rules to evaluate.";
        return false;
    }

    bool success = true;

    auto outputs = _controller->GetOutputs();
    // shared by all ports
    UDControllerPort::ChannelRanges usedChannels;
    std::set<std::string> modelMessages;

    // all serial ports must be valid ports for this controller
    // all pixel ports must be valid for this controller
    if (rules->GetMaxPixelPort() == 0 && _pixelPorts.size() > 0) {
        res += fmt::format("ERR: Attempt to upload pixel port {} but this controller does not support pixel ports.\n", _pixelPorts.begin()->second->GetPort());
        success = false;
    }
    else {
        std::vector<int> blocksAreSmart;
        blocksAreSmart.resize(std::max(100, (GetMaxPixelPort() + 3) / 4)); // models can be on ports past the max pixel port of the controller
        for (auto& it : blocksAreSmart) {
            it = 0;
        }
        for (const auto& it : _pixelPorts) {

            int block = (it.first - 1) / 4;
            blocksAreSmart[block] += it.second->AtLeastOneModelIsUsingSmartRemote() ? 1 : 0;

            if (rules->SupportsVirtualStrings()) {
                it.second->CreateVirtualStrings(rules->MergeConsecutiveVirtualStrings());
            }

            if (rules->SupportsUniversePerString() && _controller->GetType() == CONTROLLER_ETHERNET) {
                auto const ups = ((ControllerEthernet*)_controller)->IsUniversePerString();
                it.second->SetPackedStrings(!ups);
                it.second->SetSeparateUniverses(ups);
            }

            success &= it.second->Check(_controller, true, rules, res, &usedChannels, &modelMessages);

            if (it.second->GetPort() < 1 || it.second->GetPort() > rules->GetMaxPixelPort()) {
                res += fmt::format("ERR: Pixel port {} is not valid on this controller. Valid ports {}-{}.\n", it.second->GetPort(), 1, rules->GetMaxPixelPort());
                success = false;
            }
        }

        int prevBlock{-1};
        std::vector<std::string> smType;
        // try to detect errors with a mix of smart remote and non smart remote ports/models
        for (const auto& it : _pixelPorts) {

            int block = (it.first - 1) / 4;
            
            if (prevBlock != block) {
                smType = std::vector<std::string>(rules->GetSmartRemoteCount(), "");
                prevBlock = block;
            }

            if (blocksAreSmart[block] > 0) {
                if (it.second->AtLeastOneModelIsNotUsingSmartRemote()){
                    res += fmt::format("ERR: Pixel port {} has a model configured not on a smart remote but this block of 4 ports has at least one model that is configured as on a smart remote.\n", it.second->GetPort());
                    success = false;
                }

                if (rules->AllSmartRemoteTypesPerPortMustBeSame()) {
                    for (int i = 0; i < rules->GetSmartRemoteCount(); ++i) {
                        if (smType[0].empty()) {
                            smType[0] = it.second->GetSmartRemoteType(i + 1);
                        } else if (it.second->GetSmartRemoteType(i + 1) != smType[0] && !it.second->GetSmartRemoteType(i + 1).empty()) {
                            res += fmt::format("ERR: Pixel Port:{} SRID:{} has different smart remotes types for this block of 4 ports.\n", it.second->GetPort(), std::string(1, 'A' + i));
                            success = false;
                        }
                    }
                } else {
                    for (int i = 0; i < rules->GetSmartRemoteCount(); ++i) {
                        if (smType[i].empty()) {
                            smType[i] = it.second->GetSmartRemoteType(i + 1);
                        } else if (it.second->GetSmartRemoteType(i + 1) != smType[i] && !it.second->GetSmartRemoteType(i + 1).empty()) {
                            res += fmt::format("ERR: Pixel Port:{} SRID:{} has different smart remotes types for this block of 4 ports.\n", it.second->GetPort(), std::string(1, 'A' + i));
                            success = false;
                        }
                    }
                }
            }
        }

        if (rules->AllSmartRemoteTypesPerPortMustBeSame()) {
            for (const auto& it : _pixelPorts) {
                if (!it.second->AllSmartRemoteTypesSame()){
                    res += fmt::format("ERR: Pixel port {} has a models not configured all as the same smart remote type.\n", it.second->GetPort());
                    success = false;
                }
            }
        }
    }

    if (!rules->SupportsMultipleSimultaneousInputProtocols()) {
        std::string protocol = "";
        for (const auto& o : outputs) {
            if (protocol == "") {
                protocol = o->GetType();
            }
            else
            {
                if (o->GetType() != protocol) {
                    res += fmt::format("ERR: Controller only support a single input protocol at a time. {} and {} found.\n", protocol, o->GetType());
                    success = false;
                }
            }
        }
    }

    for (const auto& o : outputs) {
        if (o->GetType() == OUTPUT_E131 || o->GetType() == OUTPUT_ARTNET || o->GetType() == OUTPUT_KINET) {
            if (o->GetChannels() > rules->GetMaxInputUniverseChannels()) {
                res += fmt::format("ERR: Controller limits universe sizes to max of {} but you are trying to use {}. Universe {}.\n", rules->GetMaxInputUniverseChannels(), o->GetChannels(), o->GetUniverse());
                success = false;
            }
            if (o->GetChannels() < rules->GetMinInputUniverseChannels()) {
                res += fmt::format("ERR: Controller limits universe sizes to min of {} but you are trying to use {}. Universe {}.\n", rules->GetMinInputUniverseChannels(), o->GetChannels(), o->GetUniverse());
                success = false;
            }
        }
    }

    if (!rules->SupportsMultipleSimultaneousOutputProtocols()) {
        std::string protocol;
        for (const auto& it : _pixelPorts) {
            if (protocol == "") protocol = it.second->GetProtocol();

            if (Lower(protocol) != Lower(it.second->GetProtocol())) {
                res += fmt::format("ERR: Pixel ports only support a single protocol at a time. {} and {} found.\n", protocol, it.second->GetProtocol());
                success = false;
            }
        }

        protocol = "";
        for (const auto& it : _serialPorts) {
            if (protocol == "") protocol = it.second->GetProtocol();

            if (Lower(protocol) != Lower(it.second->GetProtocol())) {
                res += fmt::format("ERR: Serial ports only support a single protocol at a time. {} and {} found.\n", protocol, it.second->GetProtocol());
                success = false;
            }
        }
    } else if (!rules->GetPixelProtocolGroups().empty()) {
        // the protocol may vary per port but only within a group ... typically because
        // something the ports share, like the bit cell, can only be set once
        std::string protocol;
        for (const auto& it : _pixelPorts) {
            if (it.second->GetProtocol().empty()) continue;
            if (protocol == "") protocol = it.second->GetProtocol();

            if (!rules->ArePixelProtocolsCompatible(protocol, it.second->GetProtocol())) {
                res += fmt::format("ERR: Pixel port {} uses {} which cannot be used on the same controller as {}.\n",
                                   it.second->GetPort(), it.second->GetProtocol(), protocol);
                success = false;
            }
        }
    }

    if (!rules->SupportsSmartRemotes()) {
        for (const auto& it : _pixelPorts) {
            for (const auto& it2 : it.second->GetModels()) {
                if (it2->GetSmartRemote() != 0) {
                    const std::string message = fmt::format("ERR: Model {} has a smart remote set but this controller does not support smart remotes.", it2->GetModel()->GetName());
                    if (modelMessages.insert(message).second) res += message + "\n";
                    success = false;
                }
            }
        }
    } else {
        for (const auto& it : _pixelPorts) {
            int countNoSmart = 0;
            int countSmart = 0;
            for (const auto& it2 : it.second->GetModels()) {
                if (it2->GetSmartRemote() == 0) {
                    countNoSmart++;
                }
                else {
                    countSmart++;
                }
            }
            if (countSmart > 0 && countNoSmart > 0) {
                res += fmt::format("ERR: Port {} has a mix of models with smart and non smart remotes. This is not supported.\n",
                    it.second->GetPort());
                success = false;
            }
        }
    }

    if (rules->AllInputUniversesMustBeSameSize()) {
        int size = -1;
        for (const auto& it : outputs) {
            if (size == -1) size = it->GetChannels();
            if (size != it->GetChannels()) {
                res += fmt::format("ERR: All universes must be the same size. {} and {} found.\n", size, (int)it->GetChannels());
                success = false;
            }
        }
    }

    if (rules->AllInputUniversesMustBe510()) {
        for (const auto& it : outputs) {
            if (it->GetChannels() != 510) {
                res += fmt::format("ERR: All universes must be 510 channels. {} found.\n", (int)it->GetChannels());
                success = false;
            }
        }
    }

    if (rules->GetNumberOfBanks() > 1) {
        if ((int)_pixelPorts.size() <= rules->GetMaxPixelPort()) {//dont do bank checking if pixel port count is over the max of the controller, it isnt going to work anyways
            int const banksize = rules->GetBankSize();
            std::vector<int> bankSizes(rules->GetNumberOfBanks(), 0);
            std::vector<int> bankLargestPort(rules->GetNumberOfBanks(), 0);

            for (const auto& it : _pixelPorts) {
                int const bank = (it.second->GetPort() - 1) / banksize;
                if (bank < 0 || bank >= (int)bankSizes.size()) continue; // some controllers have ports past their last bank
                if (it.second->Channels() > bankSizes[bank]) {
                    bankSizes[bank] = it.second->Channels();
                    bankLargestPort[bank] = it.second->GetPort();
                }
            }

            int const sum = std::accumulate(bankSizes.begin(), bankSizes.end(), 0);
            if (sum > rules->GetMaxPixelPortChannels()) {
                // always expressed in terms of 3 channel pixels
                res += fmt::format("ERR: Controllers 'Bank' channel count [{} ({})] is over the maximum [{} ({})].\n", sum, sum / 3, rules->GetMaxPixelPortChannels(), rules->GetMaxPixelPortChannels() / 3);
                res += "     Largest ports on banks: ";
                for (int i = 0; i < rules->GetNumberOfBanks(); i++) {
                    if (i != 0) res += ", ";
                    res += fmt::format(" Bank {} - Port {} [{} ({})]", i + 1, bankLargestPort[i], bankSizes[i], bankSizes[i] / 3);
                }
                res += "\n";
                success = false;
            }
        }
    }

    if (rules->UniversesMustBeInNumericalOrder()) {
        int last = -1;

        for (const auto& it : outputs) {
            if (last >= it->GetUniverse()) {
                res += fmt::format("ERR: All universes must be in numerical order. {} followed {}.\n", it->GetUniverse(), last);
                success = false;
            }
            last = it->GetUniverse();
        }
    }

    if (rules->UniversesMustBeSequential()) {
        int seq = -1;

        for (const auto& it : outputs) {
            if (seq == -1) seq = it->GetUniverse() - 1;
            if (seq + 1 != it->GetUniverse()) {
                res += fmt::format("ERR: All universes must be sequential. {} followed {}.\n", it->GetUniverse(), seq);
                success = false;
            }
            seq = it->GetUniverse();
        }
    }

    ControllerEthernet* eth = dynamic_cast<ControllerEthernet*>(_controller);
    if (eth != nullptr) {
        if (!rules->IsValidInputProtocol(eth->GetProtocol())) {
            res += fmt::format("ERR: {} is not a protocol this controller supports.\n", eth->GetProtocol());
            success = false;
        }
    }

    if (const int perPixel = rules->GetDDPChannelsPerPixel(); perPixel > 0 && _controller->GetProtocol() == OUTPUT_DDP) {
        const auto* ddp = dynamic_cast<const DDPOutput*>(_controller->GetFirstOutput());
        if (ddp != nullptr && ddp->GetChannels() > ddp->GetChannelsPerPacket() && ddp->GetChannelsPerPacket() % perPixel != 0) {
            res += fmt::format("ERR: Channels Per Packet is {}. This controller needs a number that divides by {}, or colours can be wrong after the first packet.\n", ddp->GetChannelsPerPacket(), perPixel);
            success = false;
        }
        if (ddp != nullptr && rules->DDPStartsAtOne() && ddp->IsKeepChannelNumbers()) {
            res += "ERR: Keep Channel Numbers is on but this controller counts its DDP channels from 1. Turn it off.\n";
            success = false;
        }
        std::set<Model*> reported;
        for (const auto& it : _pixelPorts) {
            for (const auto& it2 : it.second->GetModels()) {
                Model* m = it2->GetModel();
                // a superstring's colours can be spread over several pixels
                if (m->GetStringType() == "Superstring") {
                    if (it2->Channels() % perPixel != 0 && reported.insert(m).second) {
                        res += fmt::format("ERR: Model {} has strings of {} channels but this controller reads {} channels per pixel from DDP. Give each string a number of channels that divides by {}.\n",
                            m->GetName(), it2->Channels(), perPixel, perPixel);
                        success = false;
                    }
                } else if (it2->GetChannelsPerPixel() != perPixel && reported.insert(m).second) {
                    res += fmt::format("ERR: Model {} has {} channels per node but this controller reads {} channels per pixel from DDP. Set its String Type to RGB Nodes{}.\n",
                        m->GetName(), it2->GetChannelsPerPixel(), perPixel, it2->GetChannelsPerPixel() > perPixel ? "; the controller can work out the white of RGBW pixels itself" : "");
                    success = false;
                }
            }
        }
    }

    if (rules->PixelPortsMustBeSequential()) {
        success &= CheckPixelPortsAreSequential(res);
    }

    if (rules->GetMaxSerialPort() == 0 && !rules->SupportsExtraSerialPorts() && _serialPorts.size() > 0) {
        res += fmt::format("ERR: Attempt to upload serial port {} but this controller does not support serial ports.\n", _serialPorts.begin()->second->GetPort());
        success = false;
    } else {
        for (const auto& it : _serialPorts) {
            success &= it.second->Check(_controller, false, rules, res, &usedChannels, &modelMessages);

            if (!rules->IsValidSerialPort(it.second->GetPort())) {
                res += fmt::format("ERR: Serial port {} is not valid on this controller. Valid ports {}-{}.\n", it.second->GetPort(), 1, rules->GetMaxSerialPort());
                success = false;
            }
        }
    }
    if (rules->GetMaxPWMPort() == 0 && _pwmPorts.size() > 0) {
        res += fmt::format("ERR: Attempt to upload PWM port {} but this controller does not support PWM ports.\n", _pwmPorts.begin()->second->GetPort());
        success = false;
    } else {
        for (const auto& it : _pwmPorts) {
            if (it.second->GetPort() < 1 || it.second->GetPort() > rules->GetMaxPWMPort()) {
                res += fmt::format("ERR: PWM port {} is not valid on this controller. Valid ports {}-{}.\n", it.second->GetPort(), 1, rules->GetMaxPWMPort());
                success = false;
            }
        }
    }
    if (!rules->SupportsVirtualMatrix() && _virtualMatrixPorts.size() > 0) {
        res += "ERR: Attempt to upload Virtual Matrix but this controller does not support Virtual Matrices.\n";
        success = false;
    }
    if (!rules->SupportsLEDPanelMatrix() && _ledPanelMatrixPorts.size() > 0) {
        res += "ERR: Attempt to upload LED Panel Matrix but this controller does not support LED Panel Matrices.\n";
        success = false;
    }


    if (rules->SupportsUniversePerString()) {
        std::string CO;

        for (const auto& it : _pixelPorts) {
            for (const auto& it2 : it.second->GetModels()) {
                CO = it2->GetColourOrder("RGB");
                if (strlen(CO.c_str()) > 3) {
                    const std::string message = fmt::format("ERR: Model {} has color order {} but this controller does not support it.", it2->GetModel()->GetName(), CO);
                    if (modelMessages.insert(message).second) res += message + "\n";
                    success = false;
                }
            }
        }
    }


    return success;
}

std::vector<std::vector<std::string>> UDController::ExportAsCSV(ExportSettings::SETTINGS const& settings, float brightness, int& columnSize)
{
    std::vector<std::vector<std::string>> lines;
    columnSize = 0;

    for (int i = 1; i <= GetMaxPixelPort(); i++) {
        lines.push_back(GetControllerPixelPort(i)->ExportAsCSV(settings, brightness));
	}
	for (int i = 1; i <= GetMaxSerialPort(); i++) {
        if (!IsListedSerialPort(i)) {
            continue;
        }
        lines.push_back(GetControllerSerialPort(i)->ExportAsCSV(settings, brightness));
    }

    for (auto &vm : _virtualMatrixPorts) {
        lines.push_back(vm.second->ExportAsCSV(settings, brightness));
    }

    for (auto &vm : _ledPanelMatrixPorts) {
        lines.push_back(vm.second->ExportAsCSV(settings, brightness));
    }

    // the first cell of each line is the port, the rest are models (and NULL cells)
    for (const auto& line : lines) {
        columnSize = std::max(columnSize, (int)line.size() - 1);
    }

    // with NULL cells in the rows, column N is no longer the Nth model
    const char* const label = (settings & ExportSettings::SETTINGS_MODEL_NULLS) ? "Connection" : "Model";
    std::vector<std::string> header({ "Output" });
    for (int i = 1; i <= columnSize; i++) {
        header.push_back(fmt::format("{} {}", label, i));
    }

    lines.insert(lines.begin(), header);
    return lines;
}

std::string UDController::ExportAsJSON()
{
    std::string json = "{\"pixelports\": [" ;
    for (int i = 1; i <= GetMaxPixelPort(); i++) {
        if(i != 1) json += ",";
        json += GetControllerPixelPort(i)->ExportAsJSON();
    }
    json += "], \"serialports\": [" ;
    bool firstSerial = true;
    for (int i = 1; i <= GetMaxSerialPort(); i++) {
        if (!IsListedSerialPort(i)) {
            continue;
        }
        if (!firstSerial) json += ",";
        firstSerial = false;
        json += GetControllerSerialPort(i)->ExportAsJSON();
    }
    json += "], \"virtualmatrixports\": [" ;
    bool firstVirtualMatrix = true;
    for (auto &vm : _virtualMatrixPorts) {
        if (!firstVirtualMatrix) json += ",";
        firstVirtualMatrix = false;
        json += vm.second->ExportAsJSON();
    }
    json += "], \"ledpanelmatrixports\": [" ;
    bool firstPanelMatrix = true;
    for (auto &vm : _ledPanelMatrixPorts) {
        if (!firstPanelMatrix) json += ",";
        firstPanelMatrix = false;
        json += vm.second->ExportAsJSON();
    }
    json += "]}" ;
    return json;
}

Output* UDController::GetFirstOutput() const {

    return _controller->GetFirstOutput();
}
#pragma endregion

#pragma endregion
