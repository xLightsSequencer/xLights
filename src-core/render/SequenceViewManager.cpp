/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "render/SequenceViewManager.h"

#include <algorithm>
#include <cassert>

#include "models/ModelManager.h"
#include "models/Model.h"
#include "UtilFunctions.h"
#include "utils/string_utils.h"
#include "XmlSerializer/XmlSerializingVisitor.h"
#include "utils/LayoutObjectId.h"

#include <log.h>

#define MASTER_VIEW_NAME "Master View"

#pragma region SequenceView

SequenceView::SequenceView(const std::string& name, ModelManager* modelManager)
{
	_modelManager = modelManager;
	_name = name;
	_objectId = LayoutObjectId::Generate();
}

SequenceView::SequenceView(pugi::xml_node node, ModelManager* modelManager)
{
	_modelManager = modelManager;
	Load(node);
}

void SequenceView::Load(pugi::xml_node node)
{
	_name = node.attribute("name").as_string("");
	_objectId = LayoutObjectId::Read(node);
	SetModels(node.attribute("models").as_string(""));
}

void SequenceView::SetModels(const std::string& models)
{
	_modelNames.clear();

	if (models == "") return;

	auto ms = Split(models, ',', true);
	for (const auto& m : ms)
	{
		_modelNames.push_back(m);
	}
}

void SequenceView::AddModel(const std::string& model, int pos)
{
	if (std::find(_modelNames.begin(), _modelNames.end(), Trim(model)) == _modelNames.end())
	{
        if (pos == -1)
        {
            _modelNames.push_back(Trim(model));
        }
        else
        {
            auto it = _modelNames.begin();
            for (int i = 0; i < pos && it != _modelNames.end(); ++i)
            {
                ++it;
            }
            _modelNames.insert(it, Trim(model));
        }
	}
}

void SequenceView::AddModel(const Model* model, int pos)
{
	AddModel(model->GetName(), pos);
}

void SequenceView::MoveModelAfter(const std::string& model, const std::string& after)
{
	RemoveModel(model);
	InsertModelAfter(model, after);
}

void SequenceView::MoveModelBefore(const std::string& model, const std::string& before)
{
    RemoveModel(model);
    InsertModelBefore(model, before);
}

void SequenceView::InsertModelAfter(const std::string& model, const std::string& after)
{
	if (ContainsModel(model))
	{
		RemoveModel(model);
	}

	if (after == "")
	{
		_modelNames.push_front(model);
	}
	else
	{
		for (auto it = _modelNames.begin(); it != _modelNames.end(); ++it)
		{
			if (*it == after)
			{
				++it;
				_modelNames.insert(it, model);
				return;
			}
		}

		// didnt find after so just add it to the end
		AddModel(model);
	}
}

void SequenceView::InsertModelBefore(const std::string& model, const std::string& before)
{
    if (ContainsModel(model))
    {
        RemoveModel(model);
    }

    if (before == "")
    {
        _modelNames.push_back(model);
    }
    else
    {
        for (auto it = _modelNames.begin(); it != _modelNames.end(); ++it)
        {
            if (*it == before)
            {
                _modelNames.insert(it, model);
                return;
            }
        }

        // didnt find after so just add it to the end
        AddModel(model);
    }
}

void SequenceView::RemoveModel(const std::string& model)
{
	_modelNames.remove(model);
}

void SequenceView::RemoveModel(const Model* model)
{
	RemoveModel(model->GetName());
}

void SequenceView::Save(BaseSerializingVisitor& visitor) const
{
    BaseSerializingVisitor::AttrCollector attrs;
    attrs.Add("name", _name);
    attrs.Add("models", GetModelsString());
    if (!_objectId.empty()) {
        attrs.Add(LayoutObjectId::ATTRIBUTE, _objectId);
    }
    visitor.WriteOpenTag("view", attrs, /*selfClose=*/true);
}

void SequenceView::RenameModel(const std::string& oldname, const std::string& newname)
{
	for (auto& name : _modelNames)
	{
		if (name == oldname)
		{
			name = newname;
			return;
		}
	}
}

void SequenceView::SubModelsRenamed(const std::map<std::string, std::string>& names)
{
	for (auto& name : _modelNames)
	{
		if (auto it = names.find(name); it != names.end())
		{
			name = it->second;
		}
	}
	_modelNames.remove("");
}

bool SequenceView::ContainsModel(const std::string& model)
{
	return (std::find(_modelNames.begin(), _modelNames.end(), model) != _modelNames.end());
}

std::string SequenceView::GetModelsString() const
{
	std::string models = "";
	for (auto it = _modelNames.begin(); it != _modelNames.end(); ++it)
	{
		if (models != "") models += ",";
		models += *it;
	}

	return models;
}

#pragma  endregion 

SequenceViewManager::SequenceViewManager(ModelManager* modelManager)
{
    _selectedView = 0;
	_modelManager = modelManager;
}

SequenceViewManager::~SequenceViewManager()
{
	Reset();
}

void SequenceViewManager::Load(pugi::xml_node node, int selectedView)
{
	assert(_modelManager != nullptr);

	_selectedView = selectedView;

	AddMasterView();

	for (pugi::xml_node view = node.first_child(); view; view = view.next_sibling())
	{
		_views.push_back(new SequenceView(view, _modelManager));
	}

	SanitizeViewNames();

	// In file order: a missing id is assigned, the later of two repeats is replaced.
	std::unordered_set<std::string> usedIds;
	for (auto* v : _views) {
		std::string id = v->GetObjectId();
		if (LayoutObjectId::Claim(id, usedIds)) {
			v->SetObjectId(id);
		}
	}

	if (GetView(_selectedView) == nullptr)
	{
		_selectedView = 0;
	}
}

bool SequenceViewManager::IsValidViewName(const std::string& name)
{
	return std::all_of(name.begin(), name.end(), [](unsigned char c) {
		return std::isalnum(c) || c == ' ' || c == '_' || c == '-';
	});
}

void SequenceViewManager::SanitizeViewNames()
{
	// A view name ends up comma-joined with other view names elsewhere (e.g. a
	// timing track's per-view membership CSV), so a comma embedded in the view
	// name itself breaks that parsing -- the timing can never be recognised as
	// belonging to the view. Names typed through the UI have been rejected if
	// they contain a comma since "Add View Name Validation" (#6312), but a
	// file saved before that fix, or edited outside xLights, can still have
	// one. Strip it here on load so membership works, same as if the user had
	// manually renamed the view (see issue #6830).
	for (auto* view : _views)
	{
		std::string name = view->GetName();
		if (name.find(',') == std::string::npos) continue;

		std::string sanitized = name;
		std::replace(sanitized.begin(), sanitized.end(), ',', ' ');
		size_t pos;
		while ((pos = sanitized.find("  ")) != std::string::npos) {
			sanitized.erase(pos, 1);
		}
		sanitized = Trim(sanitized);
		if (sanitized.empty()) sanitized = "View";

		std::string finalName = sanitized;
		int suffix = 1;
		while (GetView(finalName) != nullptr) {
			finalName = sanitized + " " + std::to_string(++suffix);
		}

		if (finalName != name) {
			spdlog::warn("View name '{}' contained a comma, which breaks per-view timing membership; renamed to '{}' on load.", name, finalName);
			view->SetName(finalName);
		}
	}
}

void SequenceViewManager::AddMasterView()
{
	if (GetView(MASTER_VIEW_NAME) == nullptr)
	{
		_views.push_back(new SequenceView(MASTER_VIEW_NAME, _modelManager));
	}
}

void SequenceViewManager::Save(BaseSerializingVisitor& visitor) const
{
    BaseSerializingVisitor::AttrCollector emptyAttrs;
    visitor.WriteOpenTag("views", emptyAttrs);
    for (auto* v : _views) {
        if (v->GetName() != MASTER_VIEW_NAME) {
            v->Save(visitor);
        }
    }
    visitor.WriteCloseTag();
}

SequenceView* SequenceViewManager::AddView(const std::string& name)
{
	assert(_modelManager != nullptr);

	AddMasterView();

	SequenceView* view = GetView(name);

	if (view == nullptr)
	{
		view = new SequenceView(name, _modelManager);
		_views.push_back(view);
	}
	return view;
}

void SequenceViewManager::DeleteView(const std::string& name)
{
	SequenceView* view = GetView(name);
	if (view != nullptr)
	{
		DeleteView(view);
	}
}

void SequenceViewManager::DeleteView(SequenceView* view)
{
	_views.remove(view);
	delete view;
}

void SequenceViewManager::RenameView(const std::string& oldname, const std::string& newname)
{
	SequenceView* view = GetView(oldname);

	if (view != nullptr) view->SetName(newname);
}

void SequenceViewManager::RenameModel(const std::string& oldname, const std::string& newname)
{
	for (auto it = _views.begin(); it != _views.end(); ++it)
	{
		(*it)->RenameModel(oldname, newname);
	}
}

void SequenceViewManager::SubModelsRenamed(const std::map<std::string, std::string>& names)
{
	for (auto* view : _views)
	{
		view->SubModelsRenamed(names);
	}
}

void SequenceViewManager::DeleteModel(const std::string& model)
{
	for (auto it = _views.begin(); it != _views.end(); ++it)
	{
		(*it)->RemoveModel(model);
	}
}

SequenceView* SequenceViewManager::GetView(const std::string& name) const
{
	for (auto it = _views.begin(); it != _views.end(); ++it)
	{
		if (*it != nullptr && (*it)->GetName() == name) return *it;
	}

	return nullptr;
}

void SequenceViewManager::MoveViewUp(int index) const {
    SequenceView* it = GetView(index);
    if (it == nullptr) {
        return;
    }

    SequenceView* prevIt = GetView(index - 1);
    if (prevIt == nullptr) {
        return;
    }
    std::swap(*it, *prevIt);
}

void SequenceViewManager::MoveViewDown(int index) const {
    SequenceView* it = GetView(index);
    if (it == nullptr) {
        return;
    }

    SequenceView* nextIt = GetView(index + 1);
    if (nextIt == nullptr) {
        return;
    }
    std::swap(*it, *nextIt);
}

int SequenceViewManager::GetViewIndex(const std::string& name) const
{
	int index = 0;
	for (auto it = _views.begin(); it != _views.end(); ++it)
	{
		if ((*it)->GetName() == name) return index;
		index++;
	}

	return -1;
}

SequenceView* SequenceViewManager::GetViewByObjectId(const std::string& id) const
{
	if (id.empty()) return nullptr;
	for (auto* v : _views) {
		if (v->GetObjectId() == id) return v;
	}
	return nullptr;
}

SequenceView* SequenceViewManager::GetView(int index) const
{
	int count = 0;
	for (auto it = _views.begin(); it != _views.end(); ++it)
	{
		if (count == index) return *it;
		count++;
	}

	return nullptr;
}

void SequenceViewManager::Reset()
{
	while (_views.size() > 0)
	{
		auto todelete = _views.front();
		_views.pop_front();
		delete todelete;
	}
}

void SequenceViewManager::SetSelectedView(int view)
{
	if ((size_t)view >= _views.size())
	{
		_selectedView = 0;
	}
	else
	{
		_selectedView = view;
	}
}

std::vector<std::string> SequenceViewManager::GetViewList(bool skipMaster)
{
	std::vector<std::string> strViews;
	auto views = GetViews();
	for (auto it = views.begin(); it != views.end(); ++it) {
		if ((*it)->GetName() == "Master View"  && skipMaster) {
			continue;
		}
		strViews.push_back((*it)->GetName());
	}

	return strViews;
}
