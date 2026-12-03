/**************************************************************************/
/*  solers_result_limits.cpp                                              */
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

#include "solers_result_limits.h"

#include "core/io/json.h"

int SolersResultLimits::estimate_tokens(const String &p_text) {
	int ascii_count = 0;
	int non_ascii_count = 0;
	for (int i = 0; i < p_text.length(); i++) {
		if (p_text[i] <= 127) {
			ascii_count++;
		} else {
			non_ascii_count++;
		}
	}
	return (ascii_count + 3) / 4 + non_ascii_count;
}

String SolersResultLimits::clamp_to_tokens(const String &p_text, int p_token_budget) {
	if (p_token_budget <= 0) {
		return String();
	}
	if (estimate_tokens(p_text) <= p_token_budget) {
		return p_text;
	}
	const String marker = "\n[...truncated...]\n";
	const int keep_chars = MAX(0, (p_token_budget - estimate_tokens(marker)) * 4);
	const int head = keep_chars / 2;
	const int tail = keep_chars - head;
	if (head + tail >= p_text.length()) {
		return p_text;
	}
	return p_text.substr(0, head) + marker + p_text.substr(p_text.length() - tail);
}

bool SolersResultLimits::append_bounded(Array &r_results, const Dictionary &p_entry, int p_max_results, int p_token_budget, int &r_tokens) {
	const int tokens = estimate_tokens(JSON::stringify(p_entry));
	if (r_results.size() >= p_max_results || (!r_results.is_empty() && r_tokens + tokens > MAX(1, p_token_budget))) {
		return false;
	}
	r_results.push_back(p_entry);
	r_tokens += tokens;
	return true;
}
