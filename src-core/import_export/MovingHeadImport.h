#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Converts moving head moves made with raw DMX values, in a sequence being
// imported, to Moving Head effects for the heads in the open layout.
//
// The DMX values only aim the heads they were made for. The source sequence's
// layout says how far those heads turn and which way, so each value becomes a
// direction, and the direction the pan and tilt of one of the user's heads.
//
// Scan() and Convert() only read. Apply() places the result on the open
// sequence; callers record undo around it.

#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <pugixml.hpp>

class EffectLayer;
class Element;
class Model;
class SequenceElements;
class SequencePackage;
class xLightsShowContext;

namespace MovingHeadImport {

struct Axis {
    int channel = 0;
    int fine = 0;
    double range = 180.0;
    double home = 0.0;
    double zero = 0.0;
    int reverse = 1;    // -1 when reversed
    int upsideDown = 1; // -1 when upside down
    double minDegrees = -180.0; // what a Moving Head effect can ask of this axis
    double maxDegrees = 180.0;

    // The Moving Head effect position that sends `fraction` (0..1) of full DMX.
    [[nodiscard]] double DegreesAt(double fraction) const { return (home - fraction * range) * reverse * upsideDown; }
    [[nodiscard]] double FractionAt(double degrees) const { return (home - degrees * reverse * upsideDown) / range; }
};

// Where the preview draws the beam: angle = zero + slope * fraction of full DMX.
struct AxisLine {
    double zero = 0.0;
    double slope = 0.0;
    [[nodiscard]] double At(double fraction) const { return zero + slope * fraction; }
};

// What a channel of a head is for, where it isn't aiming.
enum class Role { None, Dimmer, Shutter, Color, Gobo, Prism, Focus, Frost };

struct WheelSlot {
    int dmx = 0;
    std::array<int, 3> rgb{};
};

struct Head {
    std::string name;
    int fixture = 1; // 1..8
    double x = 0.0;  // position in the layout, left to right
    bool advanced = false;
    int channels = 0;
    Axis pan;
    Axis tilt;
    AxisLine panLine;
    AxisLine tiltLine;
    int dimmer = 0;
    int shutter = 0;
    int shutterThreshold = 1; // lit from this value up; when negative, up to its magnitude
    int shutterOpen = 255;    // what holds the shutter open
    int colorWheel = 0;
    std::vector<WheelSlot> wheel; // by DMX value, lowest first
    bool wheelDims = false;       // a wheel color of an effect also sets the dimmer
    std::map<Role, int> named;    // channels known only by their name, such as a gobo's
    std::array<int, 4> rgbw{}; // red, green, blue, white; red is 0 when the head doesn't mix its color
    [[nodiscard]] int ChannelOf(Role role) const; // 0 when the head has none
    [[nodiscard]] bool MixesColor() const { return rgbw[0] > 0; }
    [[nodiscard]] bool ShutterOpen(double dmx) const { return shutterThreshold >= 0 ? dmx >= shutterThreshold : dmx <= -shutterThreshold; }
};

// False when the model isn't a Moving Head or Moving Head Adv.
bool ReadHead(const Model* model, Head& head);

enum class Fill { Spread, Mirror, Repeat, Ends, Center };

// Which source head (0-based, left to right) each of the user's heads follows.
std::vector<int> FillPattern(int sourceHeads, int heads, Fill fill);
// Mirror and Repeat are for fewer source heads than the user has, Ends and Center for more.
bool FillApplies(Fill fill, int sourceHeads, int heads);
// What the pattern does, for the user.
std::string FillNote(Fill fill, int sourceHeads, int heads);

// A model whose nodes sit on a head's channels, such as one line of dimmers.
struct ChannelModel {
    std::string name;
    std::string stringType;
    int node = 0; // the one on this channel
};

// A row of the source sequence whose model has a node on each of several heads,
// a group of such submodels of the heads, or one submodel of each head.
struct SourceRow {
    std::string name;                    // of the row, or of the submodels where they are rows of their own
    std::vector<std::string> submodels;  // "head/submodel" for each node, when they are rows of their own
    std::string stringType;
    std::vector<std::pair<std::string, int>> nodes; // (head, channel) of each string; "" when not on a head
};

// One layer that sends to a source head's channel, and the channel of its DMX
// effects that does. On a row of its own (stringType set) other effects do too.
struct ChannelLayer {
    EffectLayer* layer = nullptr;
    int channel = 0;
    std::string stringType;
};
using ChannelStack = std::vector<ChannelLayer>; // top first

struct ScanResult {
    // Why there is nothing to convert, in words for the user. Empty when there is.
    std::string problem;
    // The problem is the user's layout, not the sequence: worth telling them.
    bool layoutProblem = false;
    // The problem is that the sequence came without its layout: Scan() again with one the user chose.
    bool needsLayout = false;

    std::vector<Head> sourceHeads; // the ones the sequence moves with DMX, left to right
    std::vector<Head> heads;       // the user's, left to right
    std::vector<int> suggested;    // for each of the user's heads, an index into sourceHeads
    bool suggestedFromGroup = false; // suggested follows a source group as large as the user's set, not Spread
    int moves = 0;

    std::map<std::string, std::vector<std::string>> sourceGroups; // groups made only of heads
    std::map<std::string, std::vector<std::string>> groups;       // the same of the user's
    std::map<std::pair<std::string, int>, ChannelModel> channelModels; // (user's head, channel)
    std::map<std::pair<std::string, int>, ChannelStack> sourceChannelRows; // (source head, channel) driven by a channel model
    std::set<std::string> sourceAxisRows; // the channel models that move heads
    std::vector<SourceRow> sourceRows;
    SequenceElements* source = nullptr; // must outlive the scan
    std::vector<std::string> notes;     // for the report

    [[nodiscard]] bool CanConvert() const { return problem.empty(); }
};

ScanResult Scan(SequenceElements& source, SequencePackage& package, xLightsShowContext& context);
// layout: the root of the source's xlights_rgbeffects.xml.
ScanResult Scan(SequenceElements& source, const pugi::xml_node& layout, xLightsShowContext& context);
// The same with the layout in a file the user chose.
ScanResult ScanWithLayoutFile(SequenceElements& source, const std::string& layoutFile, xLightsShowContext& context);

struct SetupCheck {
    std::vector<std::string> stops;    // converting would not work
    std::vector<std::string> warnings; // may be right; the user decides
};

// mapping: for each of scan.heads, an index into scan.sourceHeads or -1 for none.
SetupCheck CheckSetup(const ScanResult& scan, const std::vector<int>& mapping);

struct NewEffect {
    std::string name;
    std::string settings;
    std::string palette;
    int startMS = 0;
    int endMS = 0;
};

struct Row {
    std::string model;
    int node = -1; // of the model's first strand; -1 for the model's own row
    std::vector<std::vector<NewEffect>> layers; // top first
};

struct Conversion {
    std::vector<Row> rows;
    // Source rows with raw head moves. Importing one of them onto a converted
    // head as well would mix its DMX values with the converted moves.
    std::set<std::string> sourceRows;
    // The same for rows that only hold pan or tilt, and the user's rows of that kind on converted heads.
    std::set<std::string> sourceAxisRows;
    std::set<std::string> axisRows;
    // Dimmer, shutter, color and similar rows that were carried over, and the user's rows they went to.
    std::set<std::string> lightRows;
    std::set<std::string> lightTargets;
    std::string group;               // the row with the moves, or empty for a row for each head
    std::set<std::string> headNames; // the user's heads that were converted
    int moves = 0;
    int heads = 0;
    std::vector<std::string> notes;
};

struct Options {
    bool groupRow = true; // all moves on one row, where the user has a group that will do
    // Between moves a head goes to where its next one starts, and after the last one it faces the front.
    bool waits = true;
};

Conversion Convert(const ScanResult& scan, const std::vector<int>& mapping, const Options& options = {});

// Whether the normal import should leave this row pair to the conversion.
// sourceRow may be part of a row, such as "Pan/Strand 1/Node 1".
bool IsCovered(const Conversion& conversion, const std::string& sourceRow, const std::string& targetRow, xLightsShowContext& context);

// Whether the user has nothing to map to this row of theirs, because the
// conversion fills it or covers mapped, the source row that is mapped to it or "".
bool NeedsNoMapping(const Conversion& conversion, const std::string& mapped, const std::string& targetRow, xLightsShowContext& context);

// Whether the user may map this source row to targetRow, or with wholeRow false to a part of it.
// The import leaves out what is mapped anyway, such as from a file or before the conversion was chosen.
bool CanMap(const Conversion& conversion, const std::string& sourceRow, const std::string& targetRow, bool wholeRow, xLightsShowContext& context);

// The same for a mapping the user didn't choose: a part of a row the conversion fills
// only takes the same part of a head it converts, not what an old alias finds.
bool CanAutoMap(const Conversion& conversion, const std::string& sourceRow, const std::string& targetRow, bool wholeRow, xLightsShowContext& context);

// The user's group that would get all the moves, or "" and why there is none.
std::string FindGroup(const ScanResult& scan, const std::vector<int>& mapping, std::string& why);

struct Applied {
    int added = 0;
    int skipped = 0;   // something was already there
    int beyondEnd = 0; // after the end of the open sequence
    std::vector<std::string> moved; // rows that were in the sequence, but under the light rows
};

Applied Apply(const Conversion& conversion, xLightsShowContext& context, bool eraseExisting, bool lock);

// What Apply() did, in sentences for the user. Conversion::notes has the details.
std::vector<std::string> Summary(const Conversion& conversion, const Applied& applied);

}
