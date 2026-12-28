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

#include <atomic>
#include <limits>
#include <vector>
#include <set>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <unordered_map>

#include "Model.h"
#include "Color.h"

class ModelManager;

// What took the place of a group's member. `now` is null when a group gets something else from it than before.
struct ReplacedMember {
    Model* now = nullptr;
    bool sameNodes = false; // also for a group that holds copies of its nodes
};
using ReplacedMembers = std::unordered_map<const Model*, ReplacedMember>;

class ModelGroup : public ModelWithScreenLocation<BoxedScreenLocation>
{
    public:

        static bool AllModelsExist(pugi::xml_node node, const ModelManager& models);
        static bool RemoveNonExistentModels(pugi::xml_node node, const std::set<std::string>& allmodels);

        ModelGroup(const ModelManager &manager);
        virtual ~ModelGroup();

        // void TestNodeInit() const; // This function should be uncommented for testing issues where model group buffer styles create different numbers of nodes
        virtual unsigned int GetFirstChannel() const override;
        virtual unsigned int GetLastChannel() const override;
        // Whether the member entry `member` goes when the model `name` is
        // removed: the model itself or one of its submodels ("name/sub"),
        // ignoring surrounding whitespace. ModelRemoved's rule.
        static bool MemberGoesWithModel(const std::string& member, const std::string& name);
        // True when removing `name` changes this group's members.
        bool ListsModelOrSubmodelOf(const std::string& name) const;
        void ModelRemoved(const std::string &name);
        virtual bool ModelRenamed(const std::string &oldName, const std::string &newName) override;
        virtual bool SubModelsRenamed(const std::map<std::string, std::string>& names) override;
        void AddModel(const std::string &name);
        int GetGridSize() const;
        float GetXCentreOffset() const;
        float GetYCentreOffset() const;
        void SetXCentreOffset( float cx );
        void SetYCentreOffset( float cy );
        std::string GetDefaultCamera() const;

        bool IsSelected() const { return selected;}
        const std::vector<std::string> &ModelNames() const { return modelNames;}
        const std::vector<Model *> &Models() const { EnsureModelsCurrent(); return models;}
        const std::vector<Model *> &ActiveModels() const { EnsureModelsCurrent(); return activeModels;}
        Model* GetModel(std::string modelName) const;
        Model* GetFirstModel() const;
        std::list<Model*> GetFlatModels(bool removeDuplicates = true, bool activeOnly = true) const;
        bool ContainsModelGroup(ModelGroup* mg);
        bool ContainsModelGroup(ModelGroup* mg, std::set<Model*>& visited);
        // True when adding the named model would make this group (directly or through
        // nested groups) contain itself.
        bool MemberWouldCreateLoop(const std::string& name);
        // Which models GetAddableModels lists.
        struct AddableModels {
            bool groups = true;
            bool subModels = true;
            bool inactive = true;
            std::string layoutGroup; // only the models of this preview, or empty for all of them
        };
        // The models that can be added to this group: not its members, nor a group that
        // would create a loop. By name, with the submodels of a model right after it.
        std::vector<Model*> GetAddableModels(const AddableModels& which);
        bool DirectlyContainsModel(Model* m) const;
        bool DirectlyContainsModel(std::string const& m) const;
        bool ContainsModel(const Model* m) const;
        bool ContainsModel(const Model* m, std::list<const Model*>& visited) const;
        // As ContainsModel for any of several models, in one walk.
        bool ContainsAnyModel(const std::unordered_set<const Model*>& wanted) const;
        bool ContainsModelOrSubmodel(const Model* m) const;
        bool ContainsModelOrSubmodel(const Model* m, std::list<const Model*>& visited) const;
        bool OnlyContainsModel(const std::string& name) const;
        int GetModelCount() const { return models.size(); }
        bool RemoveDuplicates();
        bool IsModelFromBase(const std::string& modelName) const;

        virtual const std::vector<std::string> &GetBufferStyles() const override;
        virtual void GetBufferSize(const std::string &type, const std::string &camera, const std::string &transform, int &BufferWi, int &BufferHi, int stagger) const override;
        virtual void InitRenderBufferNodes(const std::string &type, const std::string &camera, const std::string &transform,
                                           std::vector<NodeBaseClassPtr>& Nodes, int& BufferWi, int& BufferHi, int stagger, bool deep = false) const override;
        virtual bool SupportsExportAsCustom() const override { return false; }
        virtual bool SupportsWiringView() const override { return false; }

        virtual int GetNumStrands() const override { return 0;}

        void Accept(BaseObjectVisitor& visitor) const override;

        void ResetModels();
        bool RebuildBuffers();

        // Whether the cloned render nodes (each carrying a raw Model* back to its
        // member) were built from different members than the group now resolves to.
        [[nodiscard]] bool NodesStale() const { return builtModels != models; }

        // Points the group at the replacements when they give it exactly what the old members did, which spares it
        // a RebuildBuffers. The old members must still be there. False when it has to be rebuilt.
        bool TakeReplacedMembers(const ReplacedMembers& replaced);

        // A group's nodes are a copy of every member's, and most groups are
        // never rendered or shown themselves. RebuildBuffers keeps only what it
        // works out from them; they are made again for the first caller that
        // needs them, and then kept.
        [[nodiscard]] uint32_t GetNodeCount() const override;
        [[nodiscard]] bool HasNodes() const override { return nodesLoaded.load(std::memory_order_acquire); }
        void EnsureNodes() const;
        // Render calls it so that no render thread is the first to need them.
        // `nested` also makes those of the groups inside this one.
        void EnsureNodesForRender(bool nested) const;
        // Whether laying out this buffer style can copy the nodes of the groups
        // inside this one. An empty style or camera is the default one.
        [[nodiscard]] bool StyleUsesNestedGroupNodes(const std::string& type, const std::string& camera) const;
        // How many nodes there are and the channels they use, without making them.
        [[nodiscard]] uint32_t GetBuiltNodeCount() const override { return builtNodeCount; }
        [[nodiscard]] const std::vector<std::pair<uint32_t, uint32_t>>& GetChannelRanges() const { return channelRanges; }
        using Model::ContainsChannel;
        bool ContainsChannel(uint32_t startChannel, uint32_t endChannel) const override;

        bool CheckForChanges() const;
        // Whether a member is somewhere else than when its nodes were last copied. Not every edit of a position
        // moves the change count CheckForChanges looks at.
        [[nodiscard]] bool MembersMoved() const;
        // How often RebuildBuffers has run: it copies every member's nodes, so loading a show should do it once.
        [[nodiscard]] uint32_t GetRebuildCount() const { return rebuildCount; }

        float GetCentreX() const { return centrex; }
        float GetCentreY() const { return centrey; }
        bool GetCentreDefined() const { return centreDefined; }
        void SetCentreX( float cx );
        void SetCentreY( float cy );
        void SetCentreDefined( bool defined );
        void SetCentreMinx( int minx );
        void SetCentreMiny( int miny );
        void SetCentreMaxx( int maxx );
        void SetCentreMaxy( int maxy );
        int GetCentreMinx() const { return minx; }
        int GetCentreMiny() const { return miny; }
        int GetCentreMaxx() const { return maxx; }
        int GetCentreMaxy() const { return maxy; }
        std::string GetLayout() const { return m_layout; }
        void SetLayout(const std::string& layout);
        const std::string& GetDefaultBufferStyle() const { return defaultBufferStyle; }
        void SetGridSize(int size);
        void SetDefaultCamera(const std::string& camera);
        
        void SetName(const std::string& newName);
        void SetPreviewSize(int w, int h);
        void SetLayoutGroup(const std::string& group);
        void SetBaseModels(const std::vector<std::string>& baseModels);
        void SetModels(const std::vector<std::string>& models);
        
        bool InitializeFromMembers();

    protected:
        static std::vector<std::string> GROUP_BUFFER_STYLES;

    private:
        int CountActiveMembers() const;

        // What RebuildBuffers works out from the nodes.
        struct Geometry {
            int bufferWi = 0;
            int bufferHt = 0;
            float midX = 0;
            float midY = 0;
            float renderWi = 0;
            float renderHt = 0;
        };
        Geometry BuildNodes(std::vector<NodeBaseClassPtr>& nodes) const;
        void SetChannelRanges();
        [[nodiscard]] uint64_t HashMemberPlacement() const;
        bool StyleCopiesNodes(const std::string& type, bool sizeOnly) const;

        int m_gridSize = 400;
        float m_xCentreOffset = 0;
        float m_yCentreOffset = 0;
        std::string m_defaultCamera = "2D";
        std::string m_layout = "minimalGrid";
        std::vector<std::string> m_baseModels;  // Models from base show
        
        // Re-resolve the cached pointers if anything has been handed out since
        // they were built. Submodels are freed by their parent Model, so a
        // name in this group can go dangling with no call reaching us.
        void EnsureModelsCurrent() const;

        // The render-facing cache (Nodes, models, activeModels, changeCount and
        // the geometry derived from them) is read from render worker threads
        // while the main thread can rebuild it - a group is rebuilt whenever a
        // member's change count moves, which happens freely during a background
        // render. Readers take it shared for the whole read; the two mutators
        // (RebuildBuffers, ResetModels) take it exclusively. cacheWriter lets
        // the mutating thread re-enter its own read paths (rebuilding walks the
        // members, and a member can be a nested group) without self-deadlock.
        //
        // Lock order is cacheLock then ModelManager::_modelMutex: readers hold
        // this across the GetModel calls that resolve member names, so nothing
        // may take it while already holding _modelMutex.
        mutable std::shared_mutex cacheLock;
        mutable std::atomic<std::thread::id> cacheWriter{};

        bool HoldsCacheWrite() const { return cacheWriter.load(std::memory_order_relaxed) == std::this_thread::get_id(); }

        std::vector<std::string> modelNames;
        mutable std::vector<Model *> models;
        mutable std::vector<Model *> activeModels;
        // The members the current Nodes were cloned from, set only by RebuildBuffers.
        std::vector<Model *> builtModels;
        // The members' change counts added up, and this group's own, as of then.
        unsigned long builtMemberChanges = 0;
        unsigned long builtChangeCount = 0;
        // Where the members were when their nodes were last copied.
        mutable uint64_t builtPlacement = 0;
        uint32_t builtNodeCount = 0;
        uint32_t rebuildCount = 0;
        std::vector<std::pair<uint32_t, uint32_t>> channelRanges; // first and last channel, sorted and merged
        mutable std::atomic<bool> nodesLoaded{ true };
        mutable std::atomic<bool> nodesWanted{ false };
        mutable unsigned int modelsGeneration = std::numeric_limits<unsigned int>::max();
        mutable bool resolvingModels = false;
        bool selected;
        std::string defaultBufferStyle;
        bool centreDefined = false;
        float centrex;
        float centrey;
        int minx = 0;
        int miny = 0;
        int maxx = 0;
        int maxy = 0;
};

