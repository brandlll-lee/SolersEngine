/**************************************************************************/
/*  file_access_scope.cpp                                                 */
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

#include "file_access_scope.h"

#include "core/io/dir_access.h"

Mutex FileAccessScope::mutex;
FileAccessScope *FileAccessScope::active = nullptr;
String FileAccessScope::working_directory;

String FileAccessScope::_normalize(const String &p_path) {
	String path = p_path.trim_prefix(R"(\\?\)").replace_char('\\', '/');
	if (path.is_relative_path()) {
		path = working_directory.path_join(path);
	}
	path = path.simplify_path().trim_suffix("/");
#ifdef WINDOWS_ENABLED
	path = path.to_lower();
#endif
	return path;
}

FileAccessScope::FileAccessScope(const String &p_directory, const HashMap<String, String> &p_redirects) {
	if (!active) {
		working_directory = DirAccess::create(DirAccess::ACCESS_FILESYSTEM)->get_current_dir();
	}
	MutexLock lock(mutex);
	directory = _normalize(p_directory);
	for (const KeyValue<String, String> &entry : p_redirects) {
		redirects[_normalize(entry.key)] = entry.value;
	}
	previous = active;
	active = this;
}

FileAccessScope::~FileAccessScope() {
	MutexLock lock(mutex);
	active = previous;
}

void FileAccessScope::allow_write(const String &p_path) {
	MutexLock lock(mutex);
	writable_files.push_back(_normalize(p_path));
}

String FileAccessScope::get_denied_path() const {
	MutexLock lock(mutex);
	return denied_path;
}

String FileAccessScope::resolve_path(const String &p_path) {
	MutexLock lock(mutex);
	if (!active) {
		return p_path;
	}
	const String path = _normalize(p_path);
	for (const KeyValue<String, String> &entry : active->redirects) {
		if (path == entry.key || path == entry.key + ".uidren" || path == entry.key + ".depren") {
			return entry.value + path.substr(entry.key.length());
		}
	}
	return p_path;
}

bool FileAccessScope::check_write(const String &p_path) {
	MutexLock lock(mutex);
	if (!active) {
		return true;
	}
	const String path = _normalize(p_path);
	lock.temp_unlock();
	bool linked = false;
	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	String ancestor = path;
	while (!ancestor.is_empty()) {
		if (access->is_link(ancestor)) {
			linked = true;
			break;
		}
		const String parent = ancestor.get_base_dir();
		if (parent == ancestor) {
			break;
		}
		ancestor = parent;
	}
	lock.temp_relock();
	for (FileAccessScope *scope = active; scope; scope = scope->previous) {
		const bool allowed = !linked && (path == scope->directory || path.begins_with(scope->directory + "/") || scope->writable_files.has(path));
		if (!allowed) {
			if (scope->denied_path.is_empty()) {
				scope->denied_path = p_path;
			}
			return false;
		}
	}
	return true;
}
