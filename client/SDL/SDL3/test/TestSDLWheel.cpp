/**
 * FreeRDP: A Remote Desktop Protocol Implementation
 * SDL Client mouse wheel conversion tests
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

#include "../sdl_wheel.hpp"

#include <iostream>

/* the units sent for count events of notches each */
static bool expect(const char* name, float notches, int count, int64_t percent, INT32 expected)
{
	SdlWheelAxis axis;
	INT32 total = 0;
	for (int i = 0; i < count; i++)
		total += axis.add(notches, percent);
	if (total == expected)
		return true;
	std::cerr << name << ": got " << total << ", expected " << expected << "\n";
	return false;
}

int TestSDLWheel(int argc, char* argv[])
{
	(void)argc;
	(void)argv;
	bool ok = true;

	ok &= expect("one notch", 1.0f, 1, 100, 120);
	ok &= expect("one notch down", -1.0f, 1, 100, -120);
	ok &= expect("fractions add up", 0.04f, 50, 100, 240);
	ok &= expect("half speed", 1.0f, 1, 50, 60);
	ok &= expect("half speed, fractions", 0.1f, 20, 50, 120);
	ok &= expect("half speed down", -0.1f, 20, 50, -120);
	ok &= expect("40 percent of a small step carries over", 0.01f, 250, 40, 120);
	ok &= expect("double speed", 1.0f, 3, 200, 720);

	return ok ? 0 : -1;
}

int main(int argc, char* argv[])
{
	return TestSDLWheel(argc, argv);
}
