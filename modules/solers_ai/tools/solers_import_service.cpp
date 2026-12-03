/**************************************************************************/
/*  solers_import_service.cpp                                             */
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

#include "modules/solers_ai/core/solers_import_service.h"

#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/object/class_db.h"
#include "editor/register_editor_types.h"

#include "modules/solers_ai/core/solers_path_utils.h"

void SolersImportService::_bind_methods() {
	ClassDB::bind_method(D_METHOD("import_file", "args"), &SolersImportService::import_file);
}

static Dictionary _import_error(const String &p_code, const String &p_message) {
	return Dictionary({ { "ok", false }, { "error", Dictionary({ { "code", p_code }, { "message", p_message } }) } });
}

static Error _import_dependency(const String &p_path) {
	SolersImportService service;
	return (bool)service.import_file(Dictionary({ { "path", p_path } })).get("ok", false) ? OK : ERR_CANT_CREATE;
}

Dictionary SolersImportService::import_file(const Dictionary &p_args) {
	const SolersPath::NormalizedPath target = SolersPath::normalize_project_path(p_args.get("path", String()));
	if (!target.valid || !FileAccess::exists(target.value)) {
		return _import_error("INVALID_PATH", target.valid ? "The source file does not exist." : target.error);
	}
	const String source_hash = FileAccess::get_sha256(target.value);
	if (p_args.has("expected_sha256") && String(p_args["expected_sha256"]) != source_hash) {
		return _import_error("STATE_CONFLICT", "The source file changed before import.");
	}
	register_editor_importers();
	ResourceFormatImporter *format = ResourceFormatImporter::get_singleton();
	Ref<ConfigFile> previous;
	previous.instantiate();
	previous->load(target.value + ".import");
	const String importer_name = previous->get_value("remap", "importer", String());
	if (importer_name == "keep" || importer_name == "skip" || previous->has_section_key("remap", "group_file")) {
		return _import_error("IMPORT_GROUP_REQUIRED", "This source requires its configured group import workflow.");
	}
	Ref<ResourceImporter> importer = importer_name.is_empty() ? format->get_importer_by_file(target.value) : format->get_importer_by_name(importer_name);
	if (importer.is_null()) {
		return _import_error("IMPORTER_UNAVAILABLE", "No registered importer supports this source.");
	}
	HashMap<StringName, Variant> options;
	List<ResourceImporter::ImportOption> definitions;
	importer->get_import_options(target.value, &definitions);
	const Dictionary supplied = p_args.get("options", Dictionary());
	for (const ResourceImporter::ImportOption &option : definitions) {
		Variant value = option.default_value;
		if (previous->has_section_key("params", option.option.name)) {
			value = previous->get_value("params", option.option.name);
		}
		options[option.option.name] = supplied.get(option.option.name, value);
	}
	for (const Variant *key = supplied.next(nullptr); key; key = supplied.next(key)) {
		if (!options.has(StringName(*key))) {
			return _import_error("INVALID_IMPORT_OPTION", vformat("Unknown import option: %s", *key));
		}
	}
	importer->handle_compatibility_options(options);
	const String base = format->get_import_base_path(target.value);
	if (DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(base.get_base_dir())) != OK) {
		return _import_error("IMPORT_DIRECTORY_FAILED", "Cannot create the project import directory.");
	}
	ResourceUID *uids = ResourceUID::get_singleton();
	ResourceUID::ID uid = uids->text_to_id(previous->get_value("remap", "uid", String()));
	if (uid == ResourceUID::INVALID_ID) {
		uid = uids->create_id_for_path(target.value);
	}
	List<String> variants;
	List<String> generated;
	Variant import_metadata;
	const ResourceLoaderImport previous_import = ResourceLoader::import;
	ResourceLoader::import = _import_dependency;
	const Error imported = importer->import(uid, target.value, base, options, &variants, &generated, &import_metadata);
	ResourceLoader::import = previous_import;
	if (imported != OK) {
		return _import_error("IMPORT_FAILED", vformat("Native import failed with error %d.", imported));
	}
	if (FileAccess::get_sha256(target.value) != source_hash) {
		return _import_error("STATE_CONFLICT", "The source changed during import.");
	}
	String remap = "[remap]\n\nimporter=" + Variant(importer->get_importer_name()).get_construct_string();
	remap += "\nimporter_version=" + itos(importer->get_format_version());
	remap += "\ntype=" + Variant(importer->get_resource_type()).get_construct_string();
	remap += "\nuid=" + Variant(uids->id_to_text(uid)).get_construct_string();
	Vector<String> destinations;
	if (!importer->get_save_extension().is_empty()) {
		if (variants.is_empty()) {
			const String output = base + "." + importer->get_save_extension();
			remap += "\npath=" + Variant(output).get_construct_string();
			destinations.push_back(output);
		} else {
			for (const String &variant : variants) {
				const String output = base + "." + variant + "." + importer->get_save_extension();
				remap += "\npath." + variant + "=" + Variant(output).get_construct_string();
				destinations.push_back(output);
			}
		}
	}
	if (import_metadata.get_type() != Variant::NIL) {
		remap += "\nmetadata=" + import_metadata.get_construct_string();
	}
	Array generated_paths;
	for (const String &file : generated) {
		generated_paths.push_back(file);
		destinations.push_back(file);
	}
	Array destination_paths;
	for (const String &file : destinations) {
		if (!FileAccess::exists(file)) {
			return _import_error("IMPORT_OUTPUT_MISSING", vformat("Importer did not write %s.", file));
		}
		destination_paths.push_back(file);
	}
	remap += "\n\n[deps]\n\nsource_file=" + Variant(target.value).get_construct_string();
	remap += "\ndest_files=" + Variant(destination_paths).get_construct_string();
	remap += "\nfiles=" + Variant(generated_paths).get_construct_string() + "\n\n[params]\n";
	for (const ResourceImporter::ImportOption &option : definitions) {
		remap += "\n" + String(option.option.name) + "=" + options[option.option.name].get_construct_string();
	}
	const String temporary = target.value + ".import.tmp";
	Ref<FileAccess> file = FileAccess::open(temporary, FileAccess::WRITE);
	if (file.is_null()) {
		return _import_error("IMPORT_SAVE_FAILED", "Cannot write import settings.");
	}
	file->store_string(remap + "\n");
	file->close();
	if (DirAccess::rename_absolute(temporary, target.value + ".import") != OK) {
		DirAccess::remove_absolute(temporary);
		return _import_error("IMPORT_SAVE_FAILED", "Cannot publish import settings.");
	}
	Ref<FileAccess> hashes = FileAccess::open(base + ".md5", FileAccess::WRITE);
	if (hashes.is_null()) {
		return _import_error("IMPORT_SAVE_FAILED", "Cannot write import hashes.");
	}
	hashes->store_line("source_md5=\"" + FileAccess::get_md5(target.value) + "\"");
	hashes->store_line("dest_md5=\"" + FileAccess::get_multiple_md5(destinations) + "\"");
	hashes->close();
	if (uids->has_id(uid)) {
		uids->set_id(uid, target.value);
	} else {
		uids->add_id(uid, target.value);
	}
	if (uids->update_cache() != OK) {
		return _import_error("UID_SAVE_FAILED", "Cannot persist the resource UID cache.");
	}
	const Ref<Resource> resource = ResourceLoader::load(target.value, String(), ResourceFormatLoader::CACHE_MODE_IGNORE_DEEP);
	if (resource.is_null()) {
		return _import_error("IMPORT_LOAD_FAILED", "The imported resource cannot be loaded.");
	}
	List<String> dependencies;
	ResourceLoader::get_dependencies(target.value, &dependencies);
	PackedStringArray dependency_paths;
	for (const String &dependency : dependencies) {
		dependency_paths.push_back(dependency);
	}
	return Dictionary({ { "ok", true }, { "data", Dictionary({ { "path", target.value }, { "uid", uids->id_to_text(uid) }, { "dependencies", dependency_paths }, { "outputs", destination_paths }, { "reimported", true } }) } });
}
