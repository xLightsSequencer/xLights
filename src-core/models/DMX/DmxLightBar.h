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

#include "DmxModel.h"
#include "ServoMotion.h"

#include <functional>
#include <list>
#include <map>
#include <string>
#include <vector>

class xlVertexColorAccumulator;

// A fixture made of a grid of identical light cells: LED bars and battens,
// blinders, segmented strobe bars, small matrix panels, moving bars. Each cell
// repeats the same block of channels, named by a string of letters
// (R G B W A U D S T Z F -), and the fixture can have its own channels before
// and after the cells (D master dimmer, S shutter/strobe, T tilt, Z zoom,
// F, - anything else, which presets can hold at a value). F is the fine byte
// of the D, T or Z just before it.
//
// Its default buffer is the cell grid, so ordinary pixel effects drive the
// cells; the dimmer and shutter are held at the levels that let the cells
// show. "DMX Channels" is the raw channel buffer the DMX effect writes.
class DmxLightBar : public DmxModel {
public:
    enum class Role { Red, Green, Blue, White, Amber, UV, CellDimmer, CellDimmerFine, CellStrobe, CellTilt, CellTiltFine, CellZoom, CellZoomFine,
                      CellUnused, Dimmer, DimmerFine, Shutter, Tilt, TiltFine, Zoom, ZoomFine, Unused };
    // PerCell: each cell's channels together. Grouped: every cell's first
    // channel, then every cell's second channel, and so on.
    enum class CellLayout { PerCell = 0, Grouped = 1 };
    // Where cell 1 is; the cells run along the rows from there.
    enum class StartCorner { TopLeft = 0, TopRight = 1, BottomLeft = 2, BottomRight = 3 };
    // How a pixel's colour reaches an RGBW cell. Mix: the part common to red,
    // green and blue goes to white and is taken out of them. Add: white gets
    // the common part and red, green and blue keep it too. RGBOnly: white
    // stays dark. A cell with white and no red, green or blue (a blinder)
    // always gets the pixel's brightness on white.
    enum class WhiteMode { Mix = 0, Add = 1, RGBOnly = 2 };

    static const std::string DMX_CHANNELS_BUFFER_STYLE;
    static constexpr int kMaxColumns = 128;
    static constexpr int kMaxRows = 64;
    static constexpr int kMaxCells = 512;
    static constexpr int kMaxLetters = 64;

    explicit DmxLightBar(const ModelManager& manager);
    ~DmxLightBar() override;

    void Accept(BaseObjectVisitor& visitor) const override { return visitor.Visit(*this); }

    // Letters a cell / the fixture-wide blocks may hold, upper case, unknown
    // letters dropped, at most kMaxLetters. A cell string ends up "RGB" when
    // nothing is left of it.
    [[nodiscard]] static std::string NormalizeCellChannels(const std::string& s);
    [[nodiscard]] static std::string NormalizeFixtureChannels(const std::string& s);
    // The job of each letter of a cell / fixture-wide string. An F after
    // anything but D, T or Z is unused.
    [[nodiscard]] static std::vector<Role> CellRoles(const std::string& letters);
    [[nodiscard]] static std::vector<Role> FixtureRoles(const std::string& letters);
    [[nodiscard]] static const char* RoleName(Role r);

    [[nodiscard]] int GetColumns() const { return _columns; }
    [[nodiscard]] int GetRows() const { return _rows; }
    [[nodiscard]] int GetNumCells() const { return _columns * _rows; }
    [[nodiscard]] const std::string& GetCellChannels() const { return _cellChannels; }
    [[nodiscard]] const std::string& GetChannelsBefore() const { return _channelsBefore; }
    [[nodiscard]] const std::string& GetChannelsAfter() const { return _channelsAfter; }
    [[nodiscard]] CellLayout GetCellLayout() const { return _cellLayout; }
    [[nodiscard]] StartCorner GetStartCorner() const { return _startCorner; }
    [[nodiscard]] bool GetZigZag() const { return _zigZag; }
    [[nodiscard]] WhiteMode GetWhiteMode() const { return _whiteMode; }
    // The master dimmer value pixel effects hold (Default, Per Preview, groups).
    [[nodiscard]] int GetDimmerLevel() const { return _dimmerLevel; }
    // The most flashes a second the SFX effect may ask for, by the strobe or
    // by switching a cell on and off; 0: no limit. Other effects are not held
    // to it.
    [[nodiscard]] int GetMaxFlashRate() const { return _maxFlashRate; }
    void SetMaxFlashRate(int hz) { _maxFlashRate = hz < 0 ? 0 : hz > kMaxFlashRateLimit ? kMaxFlashRateLimit : hz; }
    static constexpr int kMaxFlashRateLimit = 30;
    // Tilt (fixture-wide T or each cell's T): degrees between DMX 0 and full,
    // centred on straight out of the front; the time a full move takes (ms,
    // 0 = instant); and the value pixel effects hold it at.
    [[nodiscard]] int GetTiltRange() const { return _tiltRange; }
    [[nodiscard]] int GetTiltTravelMs() const { return _tiltTravelMs; }
    [[nodiscard]] int GetTiltHold() const { return _tiltHold; }
    // Zoom (Z): the beam angle in degrees at DMX 0 and at full, and the
    // value pixel effects hold it at.
    [[nodiscard]] int GetZoomAt0() const { return _zoomAt0; }
    [[nodiscard]] int GetZoomAt255() const { return _zoomAt255; }
    [[nodiscard]] int GetZoomHold() const { return _zoomHold; }
    [[nodiscard]] bool HasTilt() const { return GetFixtureChannel(Role::Tilt) >= 0; }
    [[nodiscard]] bool HasCellTilt() const { return CellLetter(Role::CellTilt) >= 0; }
    [[nodiscard]] bool HasZoom() const { return GetFixtureChannel(Role::Zoom) >= 0 || CellLetter(Role::CellZoom) >= 0; }

    // Setters that change the channel map also refresh the channel count and
    // regenerate the default node names on the next InitModel.
    void SetColumns(int n);
    void SetRows(int n);
    void SetCellChannels(const std::string& s);
    void SetChannelsBefore(const std::string& s);
    void SetChannelsAfter(const std::string& s);
    void SetCellLayout(CellLayout l);
    void SetStartCorner(StartCorner c);
    void SetZigZag(bool b);
    void SetWhiteMode(WhiteMode m) { _whiteMode = m; }
    void SetDimmerLevel(int v);
    void SetTiltRange(int degrees);
    void SetTiltTravelMs(int ms);
    void SetTiltHold(int v);
    void SetZoomAt0(int degrees);
    void SetZoomAt255(int degrees);
    void SetZoomHold(int v);
    // Loading a saved model must keep its saved node names.
    void SetUpdateNodeNames(bool b) { _updateNodeNames = b; }

    [[nodiscard]] int ComputeChannelCount() const;

    // Cell and job of each channel, indexed by 0-based channel; cell is -1
    // for the fixture-wide channels.
    struct ChannelInfo {
        int cell = -1;
        Role role = Role::Unused;
    };
    [[nodiscard]] std::vector<ChannelInfo> GetChannelInfo() const;
    // 0-based channel of `cell`'s channel at position `letter` of the cell
    // string; -1 when out of range.
    [[nodiscard]] int GetCellChannel(int cell, int letter) const;
    // 0-based channel of the first fixture-wide channel with `role`; -1 for none.
    [[nodiscard]] int GetFixtureChannel(Role role) const;
    // Position in the cell string of the first letter with `role`; -1 for none.
    [[nodiscard]] int CellLetter(Role role) const;
    // Column (0 = left) and row (0 = bottom) of cell `cell` (DMX order).
    void GetCellPosition(int cell, int& col, int& row) const;
    // Centre of cell `cell` in the model's unit box.
    void GetCellCenter(int cell, float& x, float& y) const;
    // The shutter / strobe value pixel effects hold: one that opens it.
    [[nodiscard]] int GetPixelShutterValue() const;

    // Reads 0-based channel `ch` of this model (0..255).
    using ChannelSource = std::function<int(int ch)>;
    // The light a cell gives at preview time `ms`: its colour through the
    // cell and master dimmers and the strobes. `frameMs` is the preview's
    // frame interval.
    [[nodiscard]] xlColor GetCellLight(int cell, const ChannelSource& value, uint32_t ms, uint32_t frameMs) const;
    // Where the channels send a tilt, as a fraction of its range (0 at DMX
    // 0); `cell` -1 for the fixture-wide tilt. 0.5 when there is none.
    [[nodiscard]] float GetTiltFraction(int cell, const ChannelSource& value) const;
    // Degrees from straight out of the front (up is positive) at `fraction`.
    [[nodiscard]] float TiltDegrees(float fraction) const { return (fraction - 0.5f) * (float)_tiltRange; }
    // The beam angle of `cell` in degrees: its zoom, else the fixture's
    // zoom, else the beam width.
    [[nodiscard]] float GetBeamAngle(int cell, const ChannelSource& value) const;

    // Check Sequence: tilts asked to move faster than the travel time.
    // `channel(frame, ch)` reads 0-based channel `ch` of this model at `frame`.
    [[nodiscard]] std::vector<ServoTimingIssue> CheckOutputTiming(int numFrames, int frameMs,
                                                                  const std::function<int(int frame, int ch)>& channel) const;

    // Tilts with a travel time keep moving between frames.
    [[nodiscard]] int64_t GetPreviewMemoryMs() const override;
    void AdvancePreviewState(IModelPreview* preview) override;
    // "Tilt" when the fixture tilts as a whole.
    [[nodiscard]] std::vector<std::string> GetMotionParts() const override;

    [[nodiscard]] std::vector<std::string> GenerateNodeNames() const override;
    std::list<std::string> CheckModelSettings() override;

    // White (when the cells also have red, green or blue), Amber, UV and Strobe: each cell's channel with that job,
    // one line per row of cells (bottom row first), left to right, so pixel effects run across the bar.
    [[nodiscard]] std::vector<DefaultSubModel> GetDefaultSubModels() const override;

    [[nodiscard]] const std::vector<std::string>& GetBufferStyles() const override;
    [[nodiscard]] bool IsDmxBufferStyle(const std::string& style) const override;
    void GetBufferSize(const std::string& type, const std::string& camera, const std::string& transform,
                       int& BufferWi, int& BufferHi, int stagger) const override;
    void InitRenderBufferNodes(const std::string& type, const std::string& camera, const std::string& transform,
                               std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger, bool deep = false) const override;
    // In a model group the cells are pixels: one slot per cell, placed at
    // the cell for the Per Preview styles.
    void InitGroupMemberNodes(const std::string& type, const std::string& camera, const std::string& transform,
                              std::vector<NodeBaseClassPtr>& newNodes, int& BufferWi, int& BufferHi, int stagger) const override;
    [[nodiscard]] int GetGroupHeadCount() const override { return GetNumCells(); }
    // SFX effect: each cell is a head, its level the cell's brightness.
    [[nodiscard]] int GetSfxHeadCount() const override { return GetNumCells(); }
    [[nodiscard]] SfxHeadInfo GetSfxHeadInfo(int head) const override;
    void WriteSfxHead(int head, const SfxHeadCommand& cmd, const SfxChannelSetter& set) const override;
    [[nodiscard]] const std::string& GetDmxEffectBufferStyle() const override { return DMX_CHANNELS_BUFFER_STYLE; }

    virtual void DisplayModelOnWindow(IModelPreview* preview, xlGraphicsContext* ctx,
                                      xlGraphicsProgram* solidProgram, xlGraphicsProgram* transparentProgram, bool is_3d = false,
                                      const xlColor* color = nullptr, bool allowSelected = false, bool wiring = false,
                                      bool highlightFirst = false, int highlightpixel = 0,
                                      float* boundingBox = nullptr) override;
    virtual void DisplayEffectOnWindow(IModelPreview* preview, double pointSize) override;

protected:
    void InitModel() override;
    [[nodiscard]] std::vector<DmxChannelNode::Kind> GetSubModelChannelKinds() const override;
    bool GetPartLocalMotion(int index, bool is_3d, const std::string& preview, glm::mat4& motion) const override;
    // Out of the front, and across the tilt range when it tilts.
    void AppendPreviewReach(std::vector<glm::vec3>& local) const override;

private:
    void ChannelMapChanged();
    [[nodiscard]] int NodeValue(int ch) const;
    // Tilt fractions (fixture-wide first, then each cell) in the preview
    // called `preview` at `ms`, moved on from its last frame there.
    const std::vector<float>& AdvanceTilt(const std::string& preview, int64_t ms);
    // The last ones drawn in `preview`; where the channels put them when not
    // drawn there yet or moving instantly.
    [[nodiscard]] std::vector<float> LastTilt(const std::string& preview) const;
    // Nodes for every channel, one buffer pixel per cell, with each cell's
    // channels at (bufX, bufY) = `place(cell)`; fixture-wide channels go
    // with cell 0. `screen` also puts each node at its cell in the unit box.
    void AppendCellNodes(std::vector<NodeBaseClassPtr>& newNodes, const std::function<void(int cell, int& x, int& y)>& place, bool screen) const;
    void DrawModel(IModelPreview* preview, xlGraphicsProgram* sprogram, xlGraphicsProgram* tprogram, bool active, bool is3d);

    int _columns = 8;
    int _rows = 1;
    std::string _cellChannels = "RGB";
    std::string _channelsBefore;
    std::string _channelsAfter;
    CellLayout _cellLayout = CellLayout::PerCell;
    StartCorner _startCorner = StartCorner::TopLeft;
    bool _zigZag = false;
    WhiteMode _whiteMode = WhiteMode::Mix;
    int _dimmerLevel = 255;
    int _maxFlashRate = 0;
    int _tiltRange = 180;
    int _tiltTravelMs = 0;
    int _tiltHold = 128;
    int _zoomAt0 = 4;
    int _zoomAt255 = 40;
    int _zoomHold = 0;
    bool _updateNodeNames = true;
    std::vector<Role> _cellRoles;
    std::vector<Role> _beforeRoles;
    std::vector<Role> _afterRoles;

    struct TiltState {
        std::vector<ServoTravel> travel;
        std::vector<float> fraction;
    };
    std::map<std::string, TiltState> _tiltStates;
};
