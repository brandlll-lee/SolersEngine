/**************************************************************************/
/*  scene_workspace.cpp                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "scene_workspace.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/io/resource_uid.h"
#include "core/object/class_db.h"
#include "scene/main/node.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/resource_format_text.h"

HashSet<SceneWorkspace *> SceneWorkspace::workspaces;

void SceneWorkspace::_bind_methods() {
	ClassDB::bind_static_method("SceneWorkspace", D_METHOD("open_scene", "path"), &SceneWorkspace::open_scene);
	ClassDB::bind_static_method("SceneWorkspace", D_METHOD("create_scene", "root"), &SceneWorkspace::create_scene);
	ClassDB::bind_method(D_METHOD("get_root"), &SceneWorkspace::get_root);
	ClassDB::bind_method(D_METHOD("get_path"), &SceneWorkspace::get_path);
	ClassDB::bind_method(D_METHOD("save"), &SceneWorkspace::save);
	ClassDB::bind_method(D_METHOD("set_path", "path"), &SceneWorkspace::set_path);
}

SceneWorkspace *SceneWorkspace::find_scene(const String &p_path) {
	if (p_path.is_empty()) {
		return nullptr;
	}
	for (SceneWorkspace *workspace : workspaces) {
		if (workspace->path == p_path) {
			return workspace;
		}
	}
	return nullptr;
}

Ref<SceneWorkspace> SceneWorkspace::open_scene(const String &p_path) {
	const String path = ProjectSettings::get_singleton()->localize_path(p_path).simplify_path();
	ERR_FAIL_COND_V(!path.begins_with("res://") || path.contains("..") || ResourceLoader::is_imported(path), Ref<SceneWorkspace>());
	if (SceneWorkspace *existing = find_scene(path)) {
		return Ref<SceneWorkspace>(existing);
	}
	const Ref<PackedScene> scene = ResourceLoader::load(path, "PackedScene", ResourceFormatLoader::CACHE_MODE_REUSE);
	ERR_FAIL_COND_V(scene.is_null(), Ref<SceneWorkspace>());
	Node *root = scene->instantiate(Engine::get_singleton()->is_editor_hint() ? PackedScene::GEN_EDIT_STATE_MAIN : PackedScene::GEN_EDIT_STATE_DISABLED);
	ERR_FAIL_NULL_V(root, Ref<SceneWorkspace>());
	Ref<SceneWorkspace> workspace = create_scene(root);
	workspace->set_path(path);
	return workspace;
}

Ref<SceneWorkspace> SceneWorkspace::create_scene(Node *p_root) {
	ERR_FAIL_NULL_V(p_root, Ref<SceneWorkspace>());
	for (SceneWorkspace *workspace : workspaces) {
		if (workspace->get_root() == p_root) {
			return Ref<SceneWorkspace>(workspace);
		}
	}
	ERR_FAIL_COND_V(find_scene(p_root->get_scene_file_path()), Ref<SceneWorkspace>());
	Ref<SceneWorkspace> workspace;
	workspace.instantiate();
	workspace->set_root(p_root);
	return workspace;
}

Node *SceneWorkspace::get_root() const {
	return Object::cast_to<Node>(ObjectDB::get_instance(root_id));
}

void SceneWorkspace::set_root(Node *p_root) {
	root_id = p_root ? p_root->get_instance_id() : ObjectID();
	if (p_root) {
		if (p_root->is_instance()) {
			set_path(p_root->get_scene_file_path());
		} else {
			p_root->set_scene_file_path(path);
		}
	}
}

void SceneWorkspace::set_path(const String &p_path) {
	ERR_FAIL_COND(!p_path.is_empty() && (!p_path.begins_with("res://") || p_path.contains("..")));
	SceneWorkspace *existing = find_scene(p_path);
	ERR_FAIL_COND(existing && existing != this);
	if (path != p_path) {
		path = p_path;
		refresh_source();
	}
	if (Node *root = get_root()) {
		root->set_scene_file_path(path);
	}
}

void SceneWorkspace::refresh_source() {
	source_hash = path.is_empty() || !FileAccess::exists(path) ? String() : FileAccess::get_sha256(path);
}

Error SceneWorkspace::save() {
	ERR_FAIL_COND_V(saving, ERR_BUSY);
	ERR_FAIL_COND_V(path.is_empty() || !get_root(), ERR_UNCONFIGURED);
	const String current = FileAccess::exists(path) ? FileAccess::get_sha256(path) : String();
	if (current != source_hash) {
		return ERR_BUSY;
	}
	saving = true;
	ResourceUID::ID uid = current.is_empty() ? ResourceUID::INVALID_ID : ResourceLoader::get_resource_uid(path);
	if (uid == ResourceUID::INVALID_ID && !current.is_empty()) {
		uid = ResourceFormatLoaderText::singleton->get_resource_uid(path);
	}
	if (uid == ResourceUID::INVALID_ID) {
		uid = ResourceUID::get_singleton()->create_id();
	}
	Ref<PackedScene> scene;
	scene.instantiate();
	Error error = scene->pack(get_root());
	if (error == OK) {
		error = ResourceSaver::save(scene, path);
	}
	if (error == OK) {
		error = ResourceSaver::set_uid(path, uid);
	}
	if (error == OK) {
		ResourceUID *uids = ResourceUID::get_singleton();
		if (uids->has_id(uid)) {
			uids->set_id(uid, path);
		} else {
			uids->add_id(uid, path);
		}
		refresh_source();
	}
	saving = false;
	return error;
}

SceneWorkspace::SceneWorkspace() {
	workspaces.insert(this);
}

SceneWorkspace::~SceneWorkspace() {
	workspaces.erase(this);
	if (Node *root = get_root()) {
		memdelete(root);
	}
}
