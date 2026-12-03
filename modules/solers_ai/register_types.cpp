/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "core/object/class_db.h"
#include "core/solers_script_context.h"

#ifdef TOOLS_ENABLED
#include "protocol/solers_mcp_adapter.h"
#include "protocol/solers_rpc_server.h"

#include "core/solers_import_service.h"
#include "core/solers_permission_manager.h"
#include "core/solers_project_observation.h"
#include "core/solers_reflection_service.h"
#include "core/solers_resource_service.h"
#include "core/solers_runtime.h"
#include "core/solers_runtime_observation.h"
#include "core/solers_scene_observation.h"
#include "core/solers_script_service.h"
#include "core/solers_tool_registry.h"
#endif

void solers_runtime_bridge_initialize();
void solers_runtime_bridge_uninitialize();

void initialize_solers_ai_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		GDREGISTER_CLASS(SolersScriptContext);
#ifdef TOOLS_ENABLED
		GDREGISTER_CLASS(SolersImportService);
		GDREGISTER_CLASS(SolersProjectObservation);
		GDREGISTER_CLASS(SolersRuntimeObservation);
		GDREGISTER_CLASS(SolersSceneObservation);
		GDREGISTER_CLASS(SolersPermissionManager);
		GDREGISTER_CLASS(SolersReflectionService);
		GDREGISTER_CLASS(SolersResourceService);
		GDREGISTER_CLASS(SolersScriptService);
		GDREGISTER_CLASS(SolersToolRegistry);
		GDREGISTER_CLASS(SolersRuntime);
		GDREGISTER_CLASS(SolersMCPAdapter);
		GDREGISTER_CLASS(SolersRpcServer);
		solers_script_authorities_initialize();
		solers_script_jobs_initialize();
#endif
		solers_runtime_bridge_initialize();
	}
}

void uninitialize_solers_ai_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		solers_runtime_bridge_uninitialize();
#ifdef TOOLS_ENABLED
		solers_script_jobs_uninitialize();
		solers_script_authorities_uninitialize();
#endif
	}
}
