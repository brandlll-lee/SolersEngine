/**************************************************************************/
/*  solers_runtime.cpp                                                    */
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

#include "modules/solers_ai/core/solers_runtime.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"

#include "modules/solers_ai/core/solers_permission_manager.h"
#include "modules/solers_ai/core/solers_project_observation.h"
#include "modules/solers_ai/core/solers_reflection_service.h"
#include "modules/solers_ai/core/solers_resource_service.h"
#include "modules/solers_ai/core/solers_runtime_observation.h"
#include "modules/solers_ai/core/solers_scene_observation.h"
#include "modules/solers_ai/core/solers_script_service.h"
#include "modules/solers_ai/core/solers_tool_executor.h"
#include "modules/solers_ai/core/solers_tool_registry.h"
#include "modules/solers_ai/protocol/solers_mcp_adapter.h"
#include "modules/solers_ai/protocol/solers_rpc_server.h"

void SolersRuntime::_bind_methods() {
	ClassDB::bind_method(D_METHOD("list_tools"), &SolersRuntime::list_tools);
	ClassDB::bind_method(D_METHOD("get_permissions"), &SolersRuntime::get_permissions);
	ClassDB::bind_method(D_METHOD("start_call", "name", "args", "call_id", "timeout_msec"), &SolersRuntime::start_call, DEFVAL(30000));
	ClassDB::bind_method(D_METHOD("poll_call", "call_id"), &SolersRuntime::poll_call);
	ClassDB::bind_method(D_METHOD("cancel_call", "call_id"), &SolersRuntime::cancel_call);
	ClassDB::bind_method(D_METHOD("start_rpc", "args"), &SolersRuntime::start_rpc, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("stop_rpc"), &SolersRuntime::stop_rpc);
	ClassDB::bind_method(D_METHOD("poll"), &SolersRuntime::poll);
}

SolersRuntime::SolersRuntime() {
	permissions = memnew(SolersPermissionManager);
	project = memnew(SolersProjectObservation);
	reflection = memnew(SolersReflectionService);
	resources = memnew(SolersResourceService);
	observation = memnew(SolersRuntimeObservation);
	scenes = memnew(SolersSceneObservation);
	scripts = memnew(SolersScriptService);
	registry = memnew(SolersToolRegistry);
	executor = memnew(SolersToolExecutor);
	mcp_adapter = memnew(SolersMCPAdapter);
	rpc = memnew(SolersRpcServer);
	registry->set_project_observation(project);
	registry->set_runtime_observation(observation);
	registry->set_scene_observation(scenes);
	registry->set_reflection_service(reflection);
	registry->set_permission_manager(permissions);
	registry->set_resource_service(resources);
	registry->set_script_service(scripts);
	registry->register_default_tools();
	executor->configure(registry, permissions);
	scenes->set_runtime_observation(observation);
	mcp_adapter->set_observations(project, scenes, observation);
	mcp_adapter->set_tool_registry(registry);
	mcp_adapter->set_tool_executor(executor);
	rpc->set_mcp_adapter(mcp_adapter);
	set_process(true);
}

void SolersRuntime::_notification(int p_what) {
	if (p_what == NOTIFICATION_PROCESS) {
		poll();
	}
}

Array SolersRuntime::list_tools() const {
	return registry->list_tools();
}

SolersPermissionManager *SolersRuntime::get_permissions() const {
	return permissions;
}

Dictionary SolersRuntime::start_call(const StringName &p_name, const Dictionary &p_args, const String &p_call_id, int p_timeout_msec) {
	if (p_call_id.is_empty() || p_name.is_empty() || p_timeout_msec <= 0) {
		return Dictionary({ { "ok", false }, { "error", Dictionary({ { "code", "INVALID_CALL" }, { "message", "A tool name, call ID, and positive timeout are required." } }) } });
	}
	SolersToolContext context;
	context.call_id = p_call_id;
	context.project_path = ProjectSettings::get_singleton()->get_resource_path();
	const Dictionary error = executor->start(p_name, p_args, context, p_timeout_msec);
	if (!error.is_empty()) {
		return error;
	}
	script_call_id = p_call_id;
	return Dictionary({ { "ok", true }, { "call_id", p_call_id } });
}

Dictionary SolersRuntime::poll_call(const String &p_call_id) {
	if (script_call_id.is_empty() || script_call_id != p_call_id) {
		return Dictionary({ { "ok", false }, { "error", Dictionary({ { "code", "CALL_NOT_FOUND" }, { "message", "This script does not own that call." } }) } });
	}
	poll();
	if (executor->is_terminal()) {
		script_call_id.clear();
		return executor->take_result();
	}
	return Dictionary({ { "ok", true }, { "call_id", p_call_id }, { "data", Dictionary({ { "status", "pending" }, { "approval_id", executor->get_approval_id() } }) } });
}

void SolersRuntime::cancel_call(const String &p_call_id) {
	if (!script_call_id.is_empty() && script_call_id == p_call_id) {
		executor->cancel();
	}
}

Dictionary SolersRuntime::start_rpc(const Dictionary &p_args) {
	return rpc->start(p_args);
}

Dictionary SolersRuntime::stop_rpc() {
	return rpc->stop();
}

void SolersRuntime::poll() {
	observation->poll();
	rpc->poll();
	if (!script_call_id.is_empty()) {
		executor->poll();
	}
}

SolersRuntime::~SolersRuntime() {
	rpc->stop();
	executor->cancel();
	memdelete(rpc);
	memdelete(mcp_adapter);
	memdelete(executor);
	memdelete(registry);
	memdelete(scripts);
	memdelete(resources);
	memdelete(reflection);
	memdelete(scenes);
	memdelete(observation);
	memdelete(project);
	memdelete(permissions);
}
