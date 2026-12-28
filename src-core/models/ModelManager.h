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

#include <list>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <mutex>
#include <atomic>
#include <functional>

#include "ObjectManager.h"
#include "ModelSetManager.h"
#include "utils/LayoutRenameLog.h"
#include <pugixml.hpp>

class Model;
struct ReplacedMember;
using ReplacedMembers = std::unordered_map<const Model*, ReplacedMember>;
class OutputManager;
class RenderContext;
namespace ModelEditors { struct SubModelNameChanges; }
class UICallbacks;

// How a replaced model's group memberships are reconciled against the source
// (donor) model's. Shared by the desktop Replace-Model dialog and the iPad
// ReplaceModelSheet so both behave identically.
enum class ReplaceGroupMode {
    NoChange = 0,          // leave each replaced model's own groups untouched
    ReplaceWithSource,     // replaced model ends up in exactly the source's direct groups
    MergeSourceIntoTarget  // replaced model keeps its groups and gains the source's
};

#ifdef GetObject
#undef GetObject  // Windows wingdi.h defines GetObject as GetObjectW
#endif

class ModelManager : public ObjectManager
{
    public:
        ModelManager(OutputManager* outputManager, RenderContext* rc = nullptr);
        ModelManager(const ModelManager& mm) = delete;
        ModelManager& operator=(const ModelManager& mm) = delete;
        ModelManager() = delete;

        virtual ~ModelManager();

        OutputManager* GetOutputManager() const { return _outputManager; }
        Model *operator[](const std::string &name) const;
        Model *GetModel(const std::string &name) const;
        bool IsModelValid(const Model* m) const;
        // The model, group or submodel holding layout id `id` (see
        // utils/LayoutObjectId.h), or nullptr.
        Model* GetModelByObjectId(const std::string& id) const;
        virtual BaseObject *GetObject(const std::string &name) const override;

        bool RecalcStartChannels() const;
        uint32_t GetLastChannel() const;
        void DisplayStartChannelCalcWarning() const;
        bool ReworkStartChannel() const;

        bool Rename(const std::string &oldName, const std::string &newName);
        bool RenameSubModel(const std::string &oldName, const std::string &newName);
        // Everything outside a model that names its submodels follows one edit of them in one step: groups, start channels,
        // and in the open sequence the rows and Duplicate effects. The model itself has the new names already.
        bool RenameSubModels(const std::string& model, const ModelEditors::SubModelNameChanges& changes);
        bool RenameInListOnly(const std::string &oldName, const std::string &newName);
        bool IsModelOverlapping(const Model* model) const;
        bool IsModelShadowing(const Model* m) const;
        std::list<std::string> GetModelsShadowing(const Model* m) const;
        void AddModel(Model* m);
        void ReplaceModel(const std::string &name, Model* nm);
        // ReplaceModel for several models: the groups are reset once, by Finish, and only then are the old ones
        // freed. Until then a group can still hold an old model, so finish the models before making a group.
        class Replacements {
        public:
            explicit Replacements(ModelManager& mm) : _mm(mm) {}
            ~Replacements();
            Replacements(const Replacements&) = delete;
            Replacements& operator=(const Replacements&) = delete;
            void Replace(const std::string& name, Model* nm);
            void Finish();

        private:
            ModelManager& _mm;
            std::vector<std::pair<Model*, Model*>> _models; // old (null when there was none) and new
        };
        // askAboutEffects false: the open sequence's effects on the model go
        // with it without asking (the model is gone from the layout either way).
        bool Delete(const std::string &name, bool askAboutEffects = true);
        std::string GenerateModelName(const std::string& candidateModelName,
                                      const std::function<bool(const std::string&)>& alsoTaken = nullptr) const;
        // Models added together under new names (a paste, a duplicate, an
        // import from another show) keep their Motion Parent links to each
        // other. renames maps each source name to the name the new model was
        // given. An .xmodel import uses RemapImportedReferences instead.
        void RemapMotionParents(const std::map<std::string, std::string>& renames);
        void ResetModelGroups() const;
        std::string GetLastModelOnPort(const std::string& controllerName, int port, const std::string& excludeModel, const std::string& protocol) const;
        std::string GetLastModelOnPort(const std::string& controllerName, int port, const std::string& excludeModel, const std::string& protocol, int smartReceiver) const;
        void ReplaceIPInStartChannels(const std::string& oldIP, const std::string& newIP);
        // Adds or merges a <modelGroup> from a model file imported as `name`.
        // subModelNames maps each of the file's submodel names to the name it
        // was given, so EXPORTEDMODEL/<submodel> finds the right one.
        void AddModelGroups(pugi::xml_node n, const std::string& name, const std::map<std::string, std::string>& subModelNames,
                            bool& merge, bool& ask);
        void LoadModels(pugi::xml_node modelNode, int previewW, int previewH);
        bool LoadGroups(pugi::xml_node groupNode, int previewW, int previewH);
        bool ModelHasNoDependencyOnNoController(Model* m, std::map<std::string, bool>& known, std::unordered_set<std::string>& walking) const;

        bool RenameController(const std::string& oldName, const std::string& newName);
        bool DeleteController(const std::string& name);

        // Model and group renames since the layout was last loaded or saved
        // (Rename records them; clear() and the save that records a new base
        // clear them).
        LayoutRenameLog& GetRenameLog() { return _renameLog; }
        const LayoutRenameLog& GetRenameLog() const { return _renameLog; }

        std::vector<std::string> GetLayoutGroupNames() const;

        void clear();
        void clearUIObjects();

        std::map<std::string, Model*>::const_iterator begin() const;
        std::map<std::string, Model*>::const_iterator end() const;
        unsigned int size() const;

        //Make sure the Model is deleted when done with
        Model *CreateModel(pugi::xml_node node, int previewW = 0, int previewH = 0) const;
        Model *CreateDefaultModel(const std::string &type, const std::string &startChannel = "1") const;
        RenderContext* GetRenderContext() const { return _renderContext; }
        UICallbacks* GetUICallbacks() const override;
        OutputModelManager* GetOutputModelManager() const override;
        bool IsLowDefinitionRender() const;
        bool IsValidControllerModelChain(Model* m, std::string& tip) const;
        Model *createAndAddModel(pugi::xml_node node, int previewW, int previewH);
        // createAndAddModel for a model record read from a layout file (a load, another show's layout): one with no
        // SourceVersion was saved before models carried one, so before 2026.23.2 too (see
        // XmlDeserializingModelFactory::Deserialize). RecalcStartChannels must run afterwards.
        Model* createAndAddModelFromFile(pugi::xml_node node, int previewW, int previewH);
        std::string GetModelsOnChannels(uint32_t start, uint32_t end, int perLine) const;
        std::vector<std::string> GetGroupsContainingModel(const Model* model) const;
        // Reconcile the group memberships of one or more just-replaced models
        // against a source (donor) model, per `mode`. Operates on DIRECT
        // membership including submodel entries ("Source/Strand1"), skips
        // base-folder groups, and scans the group list once for the whole
        // batch. Callers persist via their normal reload/dirty path.
        void ReconcileReplacedModelGroups(const std::string& sourceName, const std::vector<std::string>& replacedNames, ReplaceGroupMode mode);
        std::vector<std::string> GetGroupsContainingModelOrSubmodel(const Model* model) const;
        std::vector<Model*> GetModelGroups(const Model* model) const;
        std::string GenerateNewStartChannel(const std::string& lastModel = "") const;

        int GetPreviewWidth() const { return previewWidth; }
        int GetPreviewHeight() const { return previewHeight; }
        // Also resizes the groups with the grid layout, which the preview sizes. Returns whether there are any.
        // Rendering must have been stopped.
        bool SetPreviewSize(int w, int h);
        // Both return true if the base rgb effects file loaded and the merge ran (even if nothing
        // changed); false only if the base file could not be loaded. Optional 'changed' reports
        // whether any model/group content was actually modified.
        bool MergeFromBase(const std::string& baseShowDir, bool prompt, bool& acceptAll, bool& rejectAll, bool* changed = nullptr);
        static bool MergeBaseXml(const std::string& baseShowDir, pugi::xml_node localModelsNode, pugi::xml_node localGroupsNode, bool* changed = nullptr);
        std::string GetLastGeneratedModelName() const { return lastGeneratedModelName; }

        // Ruler state for model import (tracks whether dimensions were applied via ruler)
        void ClearUsedRuler() { _usedRuler = false; }
        void SetUsedRuler() { _usedRuler = true; }
        bool UsedRuler() const { return _usedRuler; }

        // A model file being imported can carry names with characters a name
        // can't have (vendor files, hand edits). The import cleans each one with
        // Model::SafeModelName and notes the change here. The caller clears the
        // record before the import (ClearImportRecord), calls
        // RemapImportedReferences once each file's models are in the show, and
        // shows ImportedNameChangesMessage() at the end.
        struct ImportedNameChange {
            std::string kind;
            std::string from;
            std::string to;
        };
        // `name` cleaned, noting the change when characters were removed. A name
        // that needs no cleaning is returned as it is. An empty name, or one with
        // nothing left, becomes `kind`; `taken` says when the cleaned name would clash, and the
        // result gets -2, -3... `taken` must also count every clean name the file
        // itself uses in the same place, so a cleaned name never takes one of them.
        std::string CleanImportedName(const std::string& kind, const std::string& name, bool allowAt,
                                      const std::function<bool(const std::string&)>& taken = nullptr) const;
        const std::vector<ImportedNameChange>& GetImportedNameChanges() const { return _importedNameChanges; }
        void ClearImportRecord();
        // Empty when nothing was changed.
        std::string ImportedNameChangesMessage() const;
        // Recorded while a model file is read: the name each of its models
        // (including shadow and associated models) and submodels was given, and
        // the groups the import made.
        //
        // The name for the model `node` (which the file calls fileName),
        // recorded: cleaned, and taken by no model in the show, no other name in
        // namesInFile (every model name the file uses, shadow and associated
        // models included) and no name this import gave another of its models.
        // So a name the import gave is never a different model's name in the
        // file, and a reference holding either kind of name finds its model.
        // The same node read again gets the name it got the first time; two
        // models the file gives one name (or none) get a name each.
        std::string NameImportedModel(pugi::xml_node node, const std::string& fileName, const std::set<std::string>& namesInFile);
        // A group the import makes doesn't take these either.
        bool IsNameGivenByImport(const std::string& name) const;
        // The names the model the file calls fileModelName gave its submodels
        // (submodel's name in the file -> name given); of two models the file
        // gives one name, the first one's are kept.
        void NoteImportedSubModelNames(const std::string& fileModelName, const std::map<std::string, std::string>& names);
        // A group the import made, for its members to be remapped.
        void NoteImportedGroup(const std::string& name);
        // The group of the show a <modelGroup> of the file became, made or
        // merged into, so the file's other groups that list it find it.
        void NoteImportedGroupName(const std::string& fileGroupName, const std::string& name);
        // Points the imported models' references to each other (start channels,
        // model chain, motion parent, shadow model, members of the groups the
        // import made, members a merge added to a layout's group) at the names
        // the models were given. finalNames maps a
        // model's name in the file to its name in the show when the caller
        // renamed it after it was read. Call once per imported file, after its
        // models are in the show; it forgets that file's names (but not the
        // changes ImportedNameChangesMessage lists). Returns the models changed.
        std::vector<std::string> RemapImportedReferences(const std::map<std::string, std::string>& finalNames = {});

        std::map<std::string, Model *> GetModels() const { return models; }

        // Bumped on every structural mutation (add / replace / delete /
        // clear) and by NoteModelPointersChanged below. The render tree folds
        // this into its change-count gate and ModelGroup re-resolves its
        // cached vectors off it, so a freed Model* can never survive in
        // either — see RenderEngine::BuildRenderTree and
        // ModelGroup::EnsureModelsCurrent. Atomic because models load in
        // parallel.
        unsigned int GetModelGeneration() const { return _modelGeneration.load(); }

        // Every Model* this manager has handed out must be treated as stale.
        // Submodels are owned and freed by their parent Model, not by the
        // map, so a submodel rebuild is invisible to the mutation sites above
        // even though GetModel("Parent/Sub") hands those pointers out and
        // model groups cache them.
        void NoteModelPointersChanged() const { _modelGeneration++; }

        // Model Sets - persistent translation-only links between models.
        // See plans/layout-group-move-lock.md and ModelSetManager.h.
        ModelSetManager& GetSetManager() { return _setManager; }
        const ModelSetManager& GetSetManager() const { return _setManager; }
        // A frozen Set moves as no unit: some member is locked or comes from
        // the base show folder (base models can't move in a child show), so
        // moving the rest would pull the arrangement apart.
        bool IsModelSetFrozen(const ModelSet* s) const;
        // Base-folder models and this show's own models can't share a Set:
        // the base merge repositions base models without knowing about Sets,
        // which leaves the local members behind (#7251).
        bool ModelsMixBaseAndLocal(const std::vector<std::string>& names) const;

    private:

    // Every Model this manager owns is freed through here. Callers are
    // supposed to drain the renderer before mutating the model list, but that
    // is a convention spread over dozens of call sites and AbortRender is
    // best-effort anyway - most sites discard the bool it returns and free on a
    // timeout. A render job that already holds the pointer then reads freed
    // memory (crash sig 38b2cfbce1, in RenderTreeData on a pool thread). So the
    // free is gated here instead: with a render in flight the model is parked
    // rather than deleted, turning every missed abort into a bounded leak plus
    // a log line. Parked models are freed by the next mutation that finds the
    // renderer idle, and unconditionally at destruction.
    void FreeModel(Model* m);
    void ResetModelGroups(const ReplacedMembers& replaced) const;
    void DrainParkedModels();

    // The layout-id chokepoint for a model entering the map (caller holds
    // _modelMutex). A model standing in for `replaced` (the same record) takes
    // its id when it has none of its own. Then any missing id, or one already held by another record, is
    // replaced by a fresh one, so the newcomer (a copy) is the one that changes.
    void AssignObjectIds(Model* model, const Model* replaced);
    // Load-time pass in file order: fills missing ids and gives the later
    // occurrence of a repeated id a fresh one. Ids already in `used` count as
    // taken; `used` is updated.
    void ClaimObjectIdsInFileOrder(pugi::xml_node parent, const char* childName, std::unordered_set<std::string>& used);
    void AddASAPWorkIfAny(uint32_t work, const std::string& from) const;
    // Marks the groups holding a member's old position for a rebuild. A start channel pass leaves the change count
    // of a model it didn't change alone, so that alone doesn't tell them.
    void MarkGroupsWithMovedMembers() const;

    OutputManager* _outputManager = nullptr;
    RenderContext* _renderContext = nullptr;
    bool _usedRuler = false;
    int previewWidth = 0;
    int previewHeight = 0;
    std::map<std::string, Model *> models;
    mutable std::recursive_mutex _modelMutex;
    std::atomic<bool> _modelsLoading;
    mutable std::atomic<unsigned int> _modelGeneration{ 0 };
    mutable std::string lastGeneratedModelName = "";
    mutable std::vector<ImportedNameChange> _importedNameChanges;
    struct ImportedModelName {
        pugi::xml_node node;
        std::string fileName;
        std::string name;
    };
    std::vector<ImportedModelName> _importedModelNames;
    // name in the file -> name given, for references: the first model of a
    // repeated name, and none for a model with no name
    std::map<std::string, std::string> ImportedNamesByFileName() const;
    std::map<std::string, std::map<std::string, std::string>> _importedSubModelNames;
    std::vector<std::string> _importedGroups;
    // group's name in the file (trimmed) -> the show's group it became
    std::map<std::string, std::string> _importedGroupNames;
    struct ImportedGroupMember {
        std::string group;
        std::string inFile; // as the file names it
        std::string added;  // as the merge added it, by the names given so far
    };
    std::vector<ImportedGroupMember> _importedGroupMembers;
    std::vector<Model*> _parkedModels;
    mutable std::mutex _parkedModelMutex;
    // Set by the destructor: nothing can be rendering any more, and the
    // RenderContext this is a member of is itself part-way through teardown,
    // so stop consulting it and just free.
    bool _destroying = false;
    ModelSetManager _setManager;
    LayoutRenameLog _renameLog;
};

