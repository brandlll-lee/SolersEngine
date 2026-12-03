/**************************************************************************/
/*  solers_runtime.h                                                      */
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

#pragma once

#include "scene/main/node.h"

class SolersMCPAdapter;
class SolersPermissionManager;
class SolersProjectObservation;
class SolersReflectionService;
class SolersResourceService;
class SolersRpcServer;
class SolersRuntimeObservation;
class SolersSceneObservation;
class SolersScriptService;
class SolersToolExecutor;
class SolersToolRegistry;

class SolersRuntime : public Node {
	GDCLASS(SolersRuntime, Node);
	SolersMCPAdapter *mcp_adapter;
	SolersPermissionManager *permissions;
	SolersProjectObservation *project;
	SolersReflectionService *reflection;
	SolersResourceService *resources;
	SolersRpcServer *rpc;
	SolersRuntimeObservation *observation;
	SolersSceneObservation *scenes;
	SolersScriptService *scripts;
	SolersToolExecutor *executor;
	SolersToolRegistry *registry;
	String script_call_id;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	Array list_tools() const;
	SolersPermissionManager *get_permissions() const;
	Dictionary start_call(const StringName &p_name, const Dictionary &p_args, const String &p_call_id, int p_timeout_msec = 30000);
	Dictionary poll_call(const String &p_call_id);
	void cancel_call(const String &p_call_id);
	Dictionary start_rpc(const Dictionary &p_args = Dictionary());
	Dictionary stop_rpc();
	void poll();
	SolersRuntime();
	~SolersRuntime();
};
