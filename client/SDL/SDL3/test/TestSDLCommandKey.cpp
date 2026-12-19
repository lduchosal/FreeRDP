/**
 * FreeRDP: A Remote Desktop Protocol Implementation
 * SDL Client Command key clipboard shortcut tests
 *
 * Copyright 2026 FreeRDP contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "../sdl_command_key.hpp"

#include <iostream>
#include <string>

static constexpr uint32_t CTRL = 0x1D;
static constexpr uint32_t LWIN = 0x15B;
static constexpr uint32_t RWIN = 0x15C;
static constexpr uint32_t KEY_C = 0x2E;
static constexpr uint32_t KEY_E = 0x12;

struct Event
{
	bool down;
	uint32_t scancode;
	bool focused = true;
};

/* what reaches the session: "+" for down, "-" for up, the scancode in hex */
static std::string run(SdlCommandKey& key, std::initializer_list<Event> events)
{
	std::string out;
	auto add = [&](bool down, uint32_t sc) {
		char buf[16] = {};
		(void)snprintf(buf, sizeof(buf), "%s%X ", down ? "+" : "-", sc);
		out += buf;
	};
	for (const auto& ev : events)
	{
		const bool command = (ev.scancode == LWIN) || (ev.scancode == RWIN);
		const auto r = key.handle(ev.down, ev.scancode, command, ev.scancode == KEY_C, ev.focused);
		for (const auto& k : r.before)
			add(k.down, k.scancode);
		if (r.forward)
			add(ev.down, ev.scancode);
	}
	return out;
}

static bool expect(const char* name, std::initializer_list<Event> events, const char* expected)
{
	SdlCommandKey key(CTRL);
	const auto got = run(key, events);
	if (got == expected)
		return true;
	std::cerr << name << ": got [" << got << "], expected [" << expected << "]\n";
	return false;
}

int TestSDLCommandKey(int argc, char* argv[])
{
	(void)argc;
	(void)argv;
	bool ok = true;

	ok &= expect("Command+C is Control+C",
	             { { true, LWIN }, { true, KEY_C }, { false, KEY_C }, { false, LWIN } },
	             "+1D +2E -2E -1D ");
	ok &= expect("Command+C twice keeps Control",
	             { { true, LWIN },
	               { true, KEY_C },
	               { false, KEY_C },
	               { true, KEY_C },
	               { false, KEY_C },
	               { false, LWIN } },
	             "+1D +2E -2E +2E -2E -1D ");
	ok &= expect("Command released before C",
	             { { true, LWIN }, { true, KEY_C }, { false, LWIN }, { false, KEY_C } },
	             "+1D +2E -1D -2E ");
	ok &= expect("Command+E is Windows+E",
	             { { true, LWIN }, { true, KEY_E }, { false, KEY_E }, { false, LWIN } },
	             "+15B +12 -12 -15B ");
	ok &= expect("Command alone taps Windows", { { true, LWIN }, { false, LWIN } }, "+15B -15B ");
	ok &= expect("Command repeats are held back",
	             { { true, LWIN }, { true, LWIN }, { true, LWIN }, { false, LWIN } }, "+15B -15B ");
	ok &= expect("Command released after a focus loss sends nothing",
	             { { true, LWIN }, { false, LWIN, false } }, "");
	ok &= expect("Plain keys are untouched", { { true, KEY_C }, { false, KEY_C } }, "+2E -2E ");
	ok &= expect("Right Command works the same",
	             { { true, RWIN }, { true, KEY_C }, { false, KEY_C }, { false, RWIN } },
	             "+1D +2E -2E -1D ");
	ok &= expect("Both Command keys with C",
	             { { true, LWIN },
	               { true, RWIN },
	               { true, KEY_C },
	               { false, KEY_C },
	               { false, RWIN },
	               { false, LWIN } },
	             "+1D +2E -2E -1D -15B ");

	return ok ? 0 : -1;
}

int main(int argc, char* argv[])
{
	return TestSDLCommandKey(argc, argv);
}
