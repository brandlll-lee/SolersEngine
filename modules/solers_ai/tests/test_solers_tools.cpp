/**************************************************************************/
/*  test_solers_tools.cpp                                                 */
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

#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "core/variant/dictionary.h"
#include "scene/3d/node_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "servers/rendering/rendering_server.h"
#include "tests/test_macros.h"
#include "tests/test_tools.h"

#include "modules/modules_enabled.gen.h"
#include "modules/solers_ai/core/solers_permission_manager.h"
#include "modules/solers_ai/core/solers_project_observation.h"
#include "modules/solers_ai/core/solers_reflection_service.h"
#include "modules/solers_ai/core/solers_resource_service.h"
#include "modules/solers_ai/core/solers_runtime_observation.h"
#include "modules/solers_ai/core/solers_scene_observation.h"
#include "modules/solers_ai/core/solers_script_context.h"
#include "modules/solers_ai/core/solers_script_service.h"
#include "modules/solers_ai/core/solers_tool.h"
#include "modules/solers_ai/core/solers_tool_executor.h"
#include "modules/solers_ai/core/solers_tool_registry.h"
#include "modules/solers_ai/protocol/solers_mcp_adapter.h"
#ifdef MODULE_GDSCRIPT_ENABLED
#include "modules/gdscript/gdscript.h"
#endif

TEST_FORCE_LINK(test_solers_tools)

namespace TestSolersTools {

class RuntimeReceipts : public EngineDebugger {
public:
	Array receipts;
	RuntimeReceipts() { singleton = this; }
	void send_message(const String &, const Array &p_data) override { receipts.append_array(p_data); }
	void send_error(const String &, const String &, int, const String &, const String &, bool, ErrorHandlerType) override {}
	void debug(bool, bool) override {}
};

TEST_CASE("[SolersRuntime][SceneTree] queued frame requests produce native debugger receipts") {
	REQUIRE(EngineDebugger::get_singleton() == nullptr);
	RuntimeReceipts debugger;
	bool captured = false;
	CHECK(debugger.capture_parse("solers", "observe_frame", Array({ "first", 1, Array() }), captured) == OK);
	CHECK(captured);
	CHECK(debugger.capture_parse("solers", "observe_frame", Array({ "second", 1, Array() }), captured) == OK);
	CHECK(captured);
	RenderingServer::get_singleton()->draw(false);
	MessageQueue::get_singleton()->flush();
	REQUIRE(debugger.receipts.size() == 2);
	CHECK(String(Dictionary(debugger.receipts[0])["call_id"]) == "first");
	CHECK(String(Dictionary(debugger.receipts[1])["call_id"]) == "second");
	CHECK((int)Dictionary(debugger.receipts[0])["runtime_epoch"] == 1);
	CHECK((bool)Dictionary(debugger.receipts[0])["ok"]);
}

#ifdef MODULE_GDSCRIPT_ENABLED
TEST_CASE("[SolersRuntime][SceneTree] script diagnostics belong to their execution") {
	REQUIRE(EngineDebugger::get_singleton() == nullptr);
	GDScriptLanguage::get_singleton()->init();
	RuntimeReceipts debugger;
	bool captured = false;
	const String failure = "extends RefCounted\nfunc run(ctx):\n\tvar values: Array = []\n\treturn values[1]\n";
	{
		ErrorDetector errors;
		REQUIRE(debugger.capture_parse("solers", "run_script", Array({ "sync-error", 1, failure, 5000 }), captured) == OK);
		CHECK(errors.has_error);
	}
	REQUIRE(debugger.receipts.size() == 1);
	const Dictionary sync = debugger.receipts[0];
	CHECK_FALSE(sync["ok"]);
	const Dictionary error = sync["error"];
	CHECK(error["code"] == "SCRIPT_RUNTIME_ERROR");
	CHECK((int)error["line"] == 4);
	CHECK(error["function"] == "run");
	CHECK_FALSE(String(error["file"]).is_empty());
	debugger.receipts.clear();

	Ref<GDScript> helper;
	helper.instantiate();
	helper->set_path("res://runtime_error_helper.gd");
	helper->set_source_code("extends RefCounted\nfunc bad():\n\tvar values: Array = []\n\treturn values[1]\n");
	REQUIRE(helper->reload() == OK);
	Ref<RefCounted> instance;
	instance.instantiate();
	instance->set_script(helper);
	SceneTree::get_singleton()->get_root()->set_meta("runtime_error_helper", instance);
	const String awaiting = "extends RefCounted\nfunc run(ctx):\n\tawait ctx.wait_physics_frames(1)\n\treturn ctx.get_subject().get_meta('runtime_error_helper').bad()\n";
	const String valid = "extends RefCounted\nfunc run(ctx):\n\tawait ctx.wait_physics_frames(2)\n\tpush_warning('valid warning')\n\treturn null\n";
	REQUIRE(debugger.capture_parse("solers", "run_script", Array({ "async-error", 1, awaiting, 5000 }), captured) == OK);
	REQUIRE(debugger.capture_parse("solers", "run_script", Array({ "valid", 1, valid, 5000 }), captured) == OK);
	{
		ErrorDetector errors;
		SceneTree::get_singleton()->physics_process(1.0 / 60.0);
		CHECK(errors.has_error);
	}
	REQUIRE(debugger.receipts.size() == 1);
	CHECK(Dictionary(debugger.receipts[0])["call_id"] == "async-error");
	CHECK_FALSE(Dictionary(debugger.receipts[0])["ok"]);
	CHECK(Dictionary(Dictionary(debugger.receipts[0])["error"])["file"] == "res://runtime_error_helper.gd");
	{
		ErrorDetector warning;
		SceneTree::get_singleton()->physics_process(1.0 / 60.0);
	}
	REQUIRE(debugger.receipts.size() == 2);
	CHECK(Dictionary(debugger.receipts[1])["call_id"] == "valid");
	CHECK(Dictionary(debugger.receipts[1])["ok"]);
	SceneTree::get_singleton()->get_root()->remove_meta("runtime_error_helper");
}

TEST_CASE("[SolersRuntime][SceneTree] context transform writes recover on terminal failure") {
	REQUIRE(EngineDebugger::get_singleton() == nullptr);
	GDScriptLanguage::get_singleton()->init();
	RuntimeReceipts debugger;
	Node3D *box = memnew(Node3D);
	box->set_name("RecoveryBox");
	SceneTree *tree = SceneTree::get_singleton();
	tree->get_root()->add_child(box);
	bool captured = false;
	const String body = "extends RefCounted\nfunc run(ctx):\n\tvar box = ctx.get_subject().get_node('RecoveryBox')\n\tctx.set_transform(box, Transform3D(Basis(), Vector3(7, 0, 0)))\n";
	auto execute = [&](const String &id, const String &tail, int timeout = 5000) {
		REQUIRE(debugger.capture_parse("solers", "run_script", Array({ id, 1, body + tail, timeout }), captured) == OK);
	};
	execute("commit", "\treturn true\n");
	REQUIRE(debugger.receipts.size() == 1);
	CHECK(Dictionary(debugger.receipts[0])["ok"]);
	CHECK(box->get_position().x == 7);
	box->set_position(Vector3());
	execute("failure", "\tctx.fail('ABORT', 'abort')\n");
	REQUIRE(debugger.receipts.size() == 2);
	CHECK_FALSE(Dictionary(debugger.receipts[1])["ok"]);
	CHECK(box->get_position() == Vector3());
	CHECK((int)Dictionary(Dictionary(debugger.receipts[1])["recovery"])["restored"] == 1);
	{
		ErrorDetector errors;
		execute("diagnostic", "\tvar values: Array = []\n\treturn values[1]\n");
		CHECK(errors.has_error);
	}
	CHECK(box->get_position() == Vector3());
	CHECK_FALSE(Dictionary(debugger.receipts[debugger.receipts.size() - 1])["ok"]);
	execute("repeat", "\tctx.set_transform(box, Transform3D(Basis(), Vector3(9, 0, 0)))\n\tctx.fail('ABORT', 'abort')\n");
	CHECK(box->get_position() == Vector3());
	execute("cancel", "\tawait ctx.get_subject().get_tree().create_timer(0.01).timeout\n\tbox.position.x = 99\n");
	CHECK(box->get_position().x == 7);
	REQUIRE(debugger.capture_parse("solers", "cancel_script", Array({ "cancel", 1 }), captured) == OK);
	CHECK(box->get_position() == Vector3());
	for (int i = 0; i < 4; i++) {
		tree->process(0.1);
		MessageQueue::get_singleton()->flush();
	}
	CHECK(box->get_position() == Vector3());
	execute("timeout", "\tawait ctx.wait_physics_frames(100)\n", 100);
	OS::get_singleton()->delay_usec(110000);
	tree->process(0.1);
	CHECK(box->get_position() == Vector3());
	const Dictionary timeout = debugger.receipts[debugger.receipts.size() - 1];
	CHECK(Dictionary(timeout["error"])["code"] == "SCRIPT_TIMEOUT");
	execute("conflict", "\tawait ctx.wait_physics_frames(100)\n");
	box->set_position(Vector3(13, 0, 0));
	REQUIRE(debugger.capture_parse("solers", "cancel_script", Array({ "conflict", 1 }), captured) == OK);
	CHECK(box->get_position().x == 13);
	const Dictionary conflict = debugger.receipts[debugger.receipts.size() - 1];
	CHECK_FALSE(Dictionary(conflict["recovery"])["complete"]);
	CHECK((int)Dictionary(conflict["recovery"])["conflicts"] == 1);
	box->set_position(Vector3());
	execute("owner", "\tawait ctx.wait_physics_frames(100)\n");
	execute("contender", "\treturn true\n");
	const Dictionary contender = debugger.receipts[debugger.receipts.size() - 1];
	CHECK_FALSE(contender["ok"]);
	CHECK(Dictionary(contender["error"])["code"] == "RUNTIME_EDIT_BUSY");
	REQUIRE(debugger.capture_parse("solers", "cancel_script", Array({ "owner", 1 }), captured) == OK);
	CHECK(box->get_position() == Vector3());
	execute("deleted", "\tawait ctx.wait_physics_frames(100)\n");
	memdelete(box);
	REQUIRE(debugger.capture_parse("solers", "cancel_script", Array({ "deleted", 1 }), captured) == OK);
	CHECK_FALSE(Dictionary(Dictionary(debugger.receipts[debugger.receipts.size() - 1])["recovery"])["complete"]);
}
#endif

class RuntimeReceiver : public Node {
	GDCLASS(RuntimeReceiver, Node);

protected:
	void _notification(int p_what) {
		if (p_what == NOTIFICATION_PHYSICS_PROCESS) {
			frames++;
		}
	}

public:
	int frames = 0;
	int after = 0;
	void completed() { after = frames; }
};

TEST_CASE("[SolersRuntime][SceneTree] native events reach input callbacks and complete physics frames") {
	RuntimeReceiver *receiver = memnew(RuntimeReceiver);
	receiver->set_physics_process(true);
	static int events = 0;
	events = 0;
	Input::get_singleton()->set_event_dispatch_function([](const Ref<InputEvent> &) { events++; });
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();
	root->add_child(receiver);
	Ref<SolersScriptContext> context;
	context.instantiate();
	context->initialize("runtime", root, String(), Dictionary(), false, PackedStringArray(), String(), String(), 0);
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(Key::F8);
	key->set_pressed(true);
	CHECK(context->input_event(key));
	CHECK(Input::get_singleton()->is_key_pressed(Key::F8));
	CHECK(events == 1);
	key = key->duplicate();
	key->set_echo(true);
	CHECK(context->input_event(key));
	Ref<InputEventMouseButton> mouse;
	mouse.instantiate();
	mouse->set_button_index(MouseButton::LEFT);
	mouse->set_pressed(true);
	CHECK(context->input_event(mouse));
	Ref<InputEventJoypadMotion> axis;
	axis.instantiate();
	axis->set_device(7);
	axis->set_axis(JoyAxis::LEFT_X);
	axis->set_axis_value(0.75);
	CHECK(context->input_event(axis));
	CHECK(Input::get_singleton()->get_joy_axis(7, JoyAxis::LEFT_X) == doctest::Approx(0.75));
	Signal wait = context->wait_physics_frames(2);
	wait.connect(callable_mp(receiver, &RuntimeReceiver::completed));
	tree->physics_process(1.0 / 60.0);
	CHECK(receiver->after == 0);
	tree->physics_process(1.0 / 60.0);
	CHECK(receiver->after == 2);
	context->finish();
	CHECK_FALSE(Input::get_singleton()->is_key_pressed(Key::F8));
	CHECK_FALSE(Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT));
	CHECK(Input::get_singleton()->get_joy_axis(7, JoyAxis::LEFT_X) == 0);
	CHECK(context->is_cancelled());
	CHECK_FALSE(context->input_event(key));
	CHECK(events >= 7);
	Input::get_singleton()->set_event_dispatch_function(nullptr);
	memdelete(receiver);
}

static void configure_registry(SolersToolRegistry &r_registry, SolersPermissionManager &r_permissions,
		SolersProjectObservation &r_project, SolersReflectionService &r_reflection,
		SolersResourceService &r_resource, SolersRuntimeObservation &r_runtime,
		SolersSceneObservation &r_scene, SolersScriptService &r_script) {
	r_permissions.set_auto_approve_permission(SolersPermissionManager::PERMISSION_OBSERVE, true);
	r_registry.set_permission_manager(&r_permissions);
	r_registry.set_project_observation(&r_project);
	r_registry.set_reflection_service(&r_reflection);
	r_registry.set_resource_service(&r_resource);
	r_registry.set_runtime_observation(&r_runtime);
	r_registry.set_scene_observation(&r_scene);
	r_registry.set_script_service(&r_script);
	r_registry.register_default_tools();
}

TEST_CASE("[SolersToolRegistry] script authority schema follows native registrations") {
	SolersPermissionManager permissions;
	SolersProjectObservation project;
	SolersReflectionService reflection;
	SolersResourceService resource;
	SolersRuntimeObservation runtime;
	SolersSceneObservation scene;
	SolersScriptService script;
	SolersToolRegistry registry;
	configure_registry(registry, permissions, project, reflection, resource, runtime, scene, script);

	const Dictionary definition = registry.get_tool_definition("editor.script");
	const Dictionary properties = Dictionary(definition["input_schema"])["properties"];
	CHECK(Dictionary(properties["authority"]) == SolersScriptService::get_authority_schema());
	CHECK_FALSE(String(Dictionary(properties["authority"])["description"]).is_empty());
	const Dictionary rejected = registry.call_tool("editor.script", Dictionary({ { "authority", "synthetic.unknown" }, { "source", "" }, { "target_path", "res://subject" } }));
	CHECK_FALSE(rejected.get("ok", true));
	CHECK(Dictionary(rejected["error"])["code"] == "TOOL_ARGUMENT_INVALID");
	Array classes({ Dictionary({ { "class_name", "Node" } }), Dictionary({ { "class_name", "Resource" } }) });
	const Dictionary first = registry.call_tool("engine.describe", Dictionary({ { "classes", classes }, { "max_results", 1 } }));
	REQUIRE(first.get("ok", false));
	const Dictionary page = first["data"];
	CHECK_FALSE(page["complete"]);
	const Dictionary second = registry.call_tool("engine.describe", Dictionary({ { "classes", classes }, { "cursor", page["next_cursor"] } }));
	REQUIRE(second.get("ok", false));
	CHECK(Dictionary(second["data"])["complete"]);
	CHECK((int)Dictionary(Array(Dictionary(second["data"])["classes"])[0])["request_index"] == 1);
}

TEST_CASE("[SolersToolRegistry] schema validation and writeOnly audit redaction are authoritative") {
	SolersPermissionManager permissions;
	SolersToolRegistry registry;
	registry.set_permission_manager(&permissions);
	registry.register_tool(memnew(SolersFunctionTool("synthetic.secret", "Secret input", Dictionary({ { "type", "object" }, { "properties", Dictionary({ { "secret", Dictionary({ { "type", "string" }, { "writeOnly", true } }) } }) }, { "required", Array({ "secret" }) }, { "additionalProperties", false } }), [](const SolersToolContext &, const Dictionary &) {
		return Dictionary({ { "ok", true }, { "data", Dictionary({ { "accepted", true } }) } });
	})));

	const Dictionary invalid = registry.call_tool("synthetic.secret", Dictionary());
	CHECK_FALSE((bool)invalid.get("ok", true));
	CHECK(Dictionary(invalid.get("error", Dictionary())).get("code", String()) == "TOOL_ARGUMENT_INVALID");
	const Dictionary redacted = registry.redact_tool_args_for_audit("synthetic.secret", Dictionary({ { "secret", "hidden" } }));
	CHECK(String(redacted.get("secret", String())) == "<redacted>");
}

TEST_CASE("[SolersToolExecutor] owns one serial slot and reaches a terminal continuation") {
	SolersPermissionManager permissions;
	SolersToolRegistry registry;
	registry.set_permission_manager(&permissions);
	int executions = 0;
	int polls = 0;
	const Dictionary schema({ { "type", "object" }, { "properties", Dictionary() }, { "additionalProperties", false } });
	registry.register_tool(memnew(SolersFunctionTool("synthetic.pending", "Pending test tool", schema, [&executions](const SolersToolContext &, const Dictionary &) {
				executions++;
				return Dictionary({ { "ok", true }, { "data", Dictionary({ { "status", "pending" }, { "poll_args", Dictionary({ { "cursor", 1 } }) } }) } }); }, [&polls](const SolersToolContext &, const Dictionary &) {
				polls++;
				return Dictionary({ { "ok", true }, { "data", Dictionary({ { "done", true } }) } }); })));

	SolersToolExecutor executor;
	executor.configure(&registry, &permissions);
	SolersToolContext context;
	context.call_id = "executor-test";
	context.permission_gate = [](SolersPermissionManager::Permission, const Dictionary &) { return Dictionary(); };
	CHECK(executor.start("synthetic.pending", Dictionary(), context, 10000).is_empty());
	const Dictionary busy = executor.start("synthetic.pending", Dictionary(), context, 10000);
	CHECK_FALSE((bool)busy.get("ok", true));
	CHECK(Dictionary(busy.get("error", Dictionary())).get("code", String()) == "TOOL_EXECUTOR_BUSY");
	executor.poll();
	CHECK(executions == 1);
	CHECK(executor.get_state() == SolersToolExecutor::STATE_CONTINUING);
	executor.poll();
	CHECK(polls == 1);
	CHECK(executor.is_terminal());
	const Dictionary terminal = executor.take_result();
	CHECK_FALSE(terminal.is_empty());
	CHECK(terminal.has("ok"));
	CHECK((bool)terminal.get("ok", false));
}

TEST_CASE("[SolersToolExecutor] approval and cancellation produce one terminal receipt") {
	SolersPermissionManager permissions;
	SolersToolRegistry registry;
	registry.set_permission_manager(&permissions);
	registry.register_tool(memnew(SolersFunctionTool("synthetic.write", "Approval test tool",
			Dictionary({ { "type", "object" }, { "properties", Dictionary() }, { "additionalProperties", false } }),
			[](const SolersToolContext &ctx, const Dictionary &) {
				const Dictionary denied = ctx.require_permission(SolersPermissionManager::PERMISSION_EDIT_FILES, Dictionary());
				return denied.is_empty() ? Dictionary({ { "ok", true }, { "data", Dictionary({ { "written", true } }) } }) : denied;
			})));
	SolersToolExecutor executor;
	executor.configure(&registry, &permissions);
	SolersToolContext context;
	context.call_id = "approval-test";
	CHECK(executor.start("synthetic.write", Dictionary(), context, 10000).is_empty());
	executor.poll();
	REQUIRE(executor.is_awaiting_approval());
	REQUIRE(permissions.approve_request(executor.get_approval_id()));
	executor.poll();
	REQUIRE(executor.is_terminal());
	const Dictionary approved = executor.take_result();
	CHECK_FALSE(approved.is_empty());
	CHECK((bool)approved.get("ok", false));

	SolersToolContext cancel_context;
	cancel_context.call_id = "cancel-test";
	CHECK(executor.start("synthetic.write", Dictionary(), cancel_context, 10000).is_empty());
	executor.cancel();
	REQUIRE(executor.is_terminal());
	const Dictionary cancelled = executor.take_result();
	CHECK_FALSE(cancelled.is_empty());
	CHECK_FALSE((bool)cancelled.get("ok", true));
	CHECK(Dictionary(cancelled.get("error", Dictionary())).get("code", String()) == "TOOL_CANCELLED");
	CHECK(executor.take_result().is_empty());
}

TEST_CASE("[SolersToolExecutor] a deadline completes pending work once without a model session") {
	SolersPermissionManager permissions;
	SolersToolRegistry registry;
	registry.set_permission_manager(&permissions);
	int completions = 0;
	registry.register_tool(memnew(SolersFunctionTool("synthetic.timeout", "Deadline test tool", Dictionary({ { "type", "object" }, { "properties", Dictionary() } }), [](const SolersToolContext &, const Dictionary &) { return Dictionary({ { "ok", true }, { "data", Dictionary({ { "status", "pending" }, { "poll_args", Dictionary() } }) } }); }, {}, [](const SolersToolContext &, const Dictionary &) { return false; }, [&completions](const SolersToolContext &p_context, const Dictionary &, const Dictionary &p_result) {
				completions++;
				CHECK(p_context.cancel_requested->is_set());
				CHECK(Dictionary(p_result.get("error", Dictionary())).get("code", String()) == "TOOL_TIMEOUT"); })));
	SolersToolExecutor executor;
	executor.configure(&registry, &permissions);
	SolersToolContext context;
	context.call_id = "deadline-test";
	REQUIRE(executor.start("synthetic.timeout", Dictionary(), context, 1000).is_empty());
	executor.poll();
	REQUIRE(executor.get_state() == SolersToolExecutor::STATE_CONTINUING);
	const uint64_t started = OS::get_singleton()->get_ticks_msec();
	while (!executor.is_terminal() && OS::get_singleton()->get_ticks_msec() - started < 2000) {
		executor.poll();
		OS::get_singleton()->delay_usec(1000);
	}
	REQUIRE(executor.is_terminal());
	executor.cancel();
	executor.poll();
	CHECK(completions == 1);
	CHECK(Dictionary(executor.take_result().get("error", Dictionary())).get("code", String()) == "TOOL_TIMEOUT");
	CHECK(executor.take_result().is_empty());
	CHECK(executor.is_idle());
}

TEST_CASE("[SolersMCPAdapter] tools/call is deferred until the shared executor reaches terminal state") {
	SolersPermissionManager permissions;
	SolersToolRegistry registry;
	registry.set_permission_manager(&permissions);
	int calls = 0;
	registry.register_tool(memnew(SolersFunctionTool("synthetic.mcp", "MCP test tool",
			Dictionary({ { "type", "object" }, { "properties", Dictionary() }, { "additionalProperties", false } }),
			[&calls](const SolersToolContext &, const Dictionary &) {
				calls++;
				return Dictionary({ { "ok", true }, { "data", Dictionary({ { "calls", calls } }) } });
			})));
	SolersToolExecutor executor;
	executor.configure(&registry, &permissions);
	SolersMCPAdapter adapter;
	adapter.set_tool_registry(&registry);
	adapter.set_tool_executor(&executor);

	const Dictionary accepted = adapter.begin_request(Dictionary({ { "jsonrpc", "2.0" }, { "id", 7 }, { "method", "tools/call" },
			{ "params", Dictionary({ { "name", "synthetic.mcp" }, { "arguments", Dictionary() } }) } }));
	CHECK((bool)accepted.get("deferred", false));
	const int64_t token = accepted.get("request_token", 0);
	REQUIRE(token > 0);
	CHECK(adapter.take_response(token).is_empty());
	adapter.poll();
	const Dictionary response = adapter.take_response(token);
	REQUIRE_FALSE(response.is_empty());
	CHECK((int)response.get("id", 0) == 7);
	CHECK((bool)Dictionary(response.get("result", Dictionary())).get("isError", true) == false);
	CHECK(calls == 1);
}

} // namespace TestSolersTools
