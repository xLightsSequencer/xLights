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
#include <string>
#include <vector>
#include <pugixml.hpp>

#include "XmlSerializer/BaseSerializingVisitor.h"

class ModelManager;
class Model;

class SequenceView
{
	ModelManager* _modelManager;
	std::string _name;
	std::string _objectId;
	std::list<std::string> _modelNames;

public:
	SequenceView(const std::string& name, ModelManager* modelManager);
	SequenceView(pugi::xml_node node, ModelManager* modelManager);
	virtual ~SequenceView() {};
	void Load(pugi::xml_node node);
	void Save(BaseSerializingVisitor& visitor) const;
	std::list<std::string> GetModels() const { return _modelNames; }
	std::string GetName() const { return _name; }
	void SetName(const std::string& name) { _name = name; }
	// Permanent layout record id (see utils/LayoutObjectId.h).
	const std::string& GetObjectId() const { return _objectId; }
	void SetObjectId(const std::string& id) { _objectId = id; }
	void AddModel(const std::string& model, int pos = -1);
	void AddModel(const Model* model, int pos = -1);
	void RemoveModel(const std::string& model);
	void RemoveModel(const Model* model);
	void RenameModel(const std::string& oldname, const std::string& newname);
	void SubModelsRenamed(const std::map<std::string, std::string>& names);
	bool ContainsModel(const std::string& model);
	std::string GetModelsString() const;
    void MoveModelAfter(const std::string& model, const std::string& after);
    void MoveModelBefore(const std::string& model, const std::string& before);
    void InsertModelAfter(const std::string& model, const std::string& after);
    void InsertModelBefore(const std::string& model, const std::string& before);
	void SetModels(const std::string& models);
};

class SequenceViewManager
{
	ModelManager* _modelManager;
	std::list<SequenceView*> _views;
	int _selectedView;

	void AddMasterView();
	void SanitizeViewNames();

public:
	// Characters a view name may contain: letters, digits, spaces,
	// underscores and hyphens. A view name is comma-joined with others
	// in a timing track's per-view membership list, so a comma breaks
	// that parsing outright; the rest of the restriction keeps names
	// usable everywhere they are echoed. Enforced at entry by every UI
	// that creates or renames a view — legacy files are repaired on load
	// by SanitizeViewNames() instead.
	static bool IsValidViewName(const std::string& name);

	SequenceViewManager() { _modelManager = nullptr; _selectedView = 0; };
	SequenceViewManager(ModelManager* modelManager);
	virtual ~SequenceViewManager();
	std::list<SequenceView*> GetViews() { AddMasterView(); return _views; }
	void SetModelManager(ModelManager* modelManager) { _modelManager = modelManager; }
	void Load(pugi::xml_node node, int selectedView);
	void Save(BaseSerializingVisitor& visitor) const;
	int GetSelectedViewIndex() const { return _selectedView; }
	SequenceView* GetSelectedView() const { return GetView(_selectedView); }
	SequenceView* AddView(const std::string& name);
	void DeleteView(const std::string& name);
	void DeleteView(SequenceView* view);
	void RenameView(const std::string& oldname, const std::string& newname);
	SequenceView* GetView(const std::string& name) const;
	int GetViewIndex(const std::string& name) const;
	SequenceView* GetView(int index) const;
	SequenceView* GetViewByObjectId(const std::string& id) const;
	void RenameModel(const std::string& oldname, const std::string& newname);
	// Submodels that a view lists were renamed (see ModelEditors::SubModelNameChanges).
	void SubModelsRenamed(const std::map<std::string, std::string>& names);
	void DeleteModel(const std::string& model);
	void Reset();
    int GetViewCount() const { return _views.size(); }
	std::vector<std::string> GetViewList(bool skipMaster = true);
    void MoveViewUp(int index) const;
    void MoveViewDown(int index) const;

protected:
    friend class SequenceElements;
    // This is in protected section with SequenceElements as a friend class.
    // Don't call this directly to set the view call SetCurrentView in
    // SequenceElements and let it call this method.
    void SetSelectedView(int view);
};
