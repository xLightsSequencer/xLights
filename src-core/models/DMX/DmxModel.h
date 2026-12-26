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

#include "../Model.h"
#include "DmxChannelNode.h"

#include <algorithm>
#include <memory>
#include <set>
class DmxBeamAbility;
class DmxColorAbility;
class DmxDimmerAbility;
class DmxOpticsAbility;
class DmxGoboAbility;
class DmxPrismAbility;
class DmxPresetAbility;
class DmxShutterAbility;
class Mesh;

class DmxModel : public ModelWithScreenLocation<BoxedScreenLocation>
{
    public:
        DmxModel(const ModelManager &manager);
        virtual ~DmxModel();

        static void DrawInvalid(xlGraphicsProgram* pg, ModelScreenLocation* msl, bool is_3d, bool applyTransform);

        virtual void GetBufferSize(const std::string &type, const std::string &camera, const std::string &transform,
                                   int &BufferWi, int &BufferHi, int stagger) const override;
        virtual void InitRenderBufferNodes(const std::string &type, const std::string &camera, const std::string &transform,
                                           std::vector<NodeBaseClassPtr> &Nodes, int &BufferWi, int &BufferHi, int stagger, bool deep = false) const override;

        virtual std::string GetDimension() const override { return ""; }

        [[nodiscard]] bool HasBeamAbility() const { return nullptr != beam_ability ; }
        [[nodiscard]] DmxBeamAbility* GetBeamAbility() const { return beam_ability.get(); }
        [[nodiscard]] bool HasColorAbility() const { return nullptr != color_ability ; }
        [[nodiscard]] DmxColorAbility* GetColorAbility() const { return color_ability.get(); }
        [[nodiscard]] bool HasPresetAbility() const { return nullptr != preset_ability ; }
        [[nodiscard]] DmxPresetAbility* GetPresetAbility() const { return preset_ability.get(); }
        [[nodiscard]] bool HasShutterAbility() const { return nullptr != shutter_ability ; }
        [[nodiscard]] DmxShutterAbility* GetShutterAbility() const { return shutter_ability.get(); }
        [[nodiscard]] bool HasDimmerAbility() const { return nullptr != dimmer_ability ; }
        [[nodiscard]] DmxDimmerAbility* GetDimmerAbility() const { return dimmer_ability.get(); }
        [[nodiscard]] bool HasOpticsAbility() const { return nullptr != optics_ability; }
        [[nodiscard]] DmxOpticsAbility* GetOpticsAbility() const { return optics_ability.get(); }
        [[nodiscard]] bool HasGoboAbility() const { return nullptr != gobo_ability; }
        [[nodiscard]] DmxGoboAbility* GetGoboAbility() const { return gobo_ability.get(); }
        [[nodiscard]] bool HasPrismAbility() const { return nullptr != prism_ability; }
        [[nodiscard]] DmxPrismAbility* GetPrismAbility() const { return prism_ability.get(); }
        void InitColorAbility(int type);

        virtual void EnableFixedChannels(xlColorVector& pixelVector) const;
        virtual bool SupportsExportAsCustom() const override { return false; }
        virtual bool SupportsWiringView() const override { return false; }
        virtual int GetNumPhysicalStrings() const override { return 1; }
        virtual int GetNumStrings() const override { return _dmxChannelCount; }
        virtual bool IsDMXModel() const override { return true; }

        [[nodiscard]] int GetDmxChannelCount() const { return _dmxChannelCount; }
        void SetDmxChannelCount(int val) { _dmxChannelCount = std::max(0, val); }
        virtual std::list<std::string> CheckModelSettings() override;
        [[nodiscard]] virtual std::list<std::string> GetFileReferences() override;
        [[nodiscard]] virtual bool CleanupFileLocations(RenderContext* ctx) override;

        [[nodiscard]] virtual std::vector<std::string> GenerateNodeNames() const;
        // The generated names as a user may store them: without the characters a name cannot hold, and with a number
        // after a name that is used twice or is in taken.
        [[nodiscard]] std::vector<std::string> GenerateValidNodeNames(std::set<std::string> taken = {}) const;

        virtual std::vector<PWMOutput> GetPWMOutputs() const override;
        virtual void GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const;
        void UpdateChannelCount(int num_channels, bool do_work);

        // A submodel's node for a channel turns a pixel's colour into the channel's value by the channel's job: a
        // red, green or blue channel takes that part of the colour, any other channel the colour's brightness.
        [[nodiscard]] NodeBaseClass* CreateSubModelNode(size_t idx) const override;

        using Model::GetPartMotion;
        [[nodiscard]] bool GetPartMotion(const std::string& part, bool is_3d, const std::string& preview, glm::mat4& motion) const override;
        // The model's box, its meshes at rest, and what AppendPreviewReach adds.
        void GetPreviewExtent(std::vector<glm::vec3>& points) const override;
        [[nodiscard]] bool IsWaitingForFiles() const override;

    protected:
        virtual void InitModel() override;

        // The meshes the 3D preview draws. GetMeshPlacement takes them from the
        // coordinates Mesh::Draw is given to the model's own.
        [[nodiscard]] virtual std::vector<const Mesh*> GetMeshes() const { return {}; }
        [[nodiscard]] virtual glm::mat4 GetMeshPlacement() const { return glm::mat4(1.0f); }

        // Points in the model's own drawing coordinates (before its screen
        // location) that its beams reach at rest, or wherever they can point.
        virtual void AppendPreviewReach(std::vector<glm::vec3>& local) const {}

        // Motion of moving part `index` (an entry of GetMotionParts()) in
        // model-local coordinates, where it is in the preview named `preview`.
        virtual bool GetPartLocalMotion(int index, bool is_3d, const std::string& preview, glm::mat4& motion) const { return false; }

        // The kind of each channel's node in a submodel (see CreateSubModelNode), indexed by 0-based channel.
        // Red, Green, Blue or Level; channels past the end are Level.
        [[nodiscard]] virtual std::vector<DmxChannelNode::Kind> GetSubModelChannelKinds() const;
        void PrepareSubModels() override;
        // GetSubModelChannelKinds as of the last Setup
        std::vector<DmxChannelNode::Kind> _subModelKinds;

        // A part of the fixture that gets a default submodel of its own: its
        // name and its channels (1-based), none when the fixture lacks it.
        struct SubModelPart {
            std::string name;
            std::vector<int> channels;
        };
        // One submodel per part with channels, all of them on one pixel.
        [[nodiscard]] static std::vector<DefaultSubModel> PartSubModels(const std::vector<SubModelPart>& parts);
        // Warnings for the submodels named after a part that hold another
        // part's channel, or none of their own: one that was edited doesn't
        // follow a change to the channels.
        [[nodiscard]] std::list<std::string> CheckPartSubModels(const std::vector<SubModelPart>& parts) const;

        virtual int GetChannelValue( int channel, bool bits16) const;
        int GetChannelValue(int channel_coarse, int channel_fine) const;
        void SetNodeNames(const std::string& default_names, bool force = false);

        int _dmxChannelCount = 1;
        std::unique_ptr<DmxBeamAbility> beam_ability{ nullptr };
        std::unique_ptr<DmxColorAbility> color_ability{ nullptr };
        std::unique_ptr<DmxPresetAbility> preset_ability{ nullptr };
        std::unique_ptr<DmxShutterAbility> shutter_ability{ nullptr };
        std::unique_ptr<DmxDimmerAbility> dimmer_ability{ nullptr };
        std::unique_ptr<DmxOpticsAbility> optics_ability{ nullptr };
        std::unique_ptr<DmxGoboAbility> gobo_ability{ nullptr };
        std::unique_ptr<DmxPrismAbility> prism_ability{ nullptr };
};

