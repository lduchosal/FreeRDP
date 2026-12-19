/**
 * FreeRDP: A Remote Desktop Protocol Implementation
 * SDL Client: Command key clipboard shortcuts on macOS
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

#pragma once

#include <cstdint>
#include <vector>

/* Command+C, Command+V and Command+X act as Control+C, V and X in the session, like the "use
 * the Command key for clipboard operations" option of the Microsoft clients on macOS. Command
 * alone, or with any other key, stays the Windows key.
 *
 * Which key follows Command is not known when Command goes down, so Command is held back until
 * then: a clipboard key sends Control instead, any other key sends the held back Windows key
 * first, and Command released alone taps the Windows key. Command released after the window
 * lost the focus (Command+Tab, Command+Space) sends nothing, where the Windows key used to open
 * the start menu of the session. */
class SdlCommandKey
{
  public:
	struct Key
	{
		bool down;
		uint32_t scancode;
	};

	struct Result
	{
		std::vector<Key> before; /* keys to send before the event */
		bool forward = true;     /* send the event itself */
	};

	explicit SdlCommandKey(uint32_t control) : _control(control)
	{
	}

	/** @param command the key is a Command (Windows) key
	 *  @param clipboard the key is C, V or X in the current layout
	 *  @param focused the window has the keyboard focus */
	[[nodiscard]] Result handle(bool down, uint32_t scancode, bool command, bool clipboard,
	                            bool focused)
	{
		Result r;
		if (command)
		{
			if (down)
			{
				/* a repeat, or the other Command key, while one is held back or mapped */
				if ((_pending != 0) || _asControl)
					r.forward = false;
				else if (_sent == 0)
				{
					_pending = scancode;
					r.forward = false;
				}
				return r;
			}

			if (_asControl)
			{
				_asControl = false;
				r.before.push_back({ false, _control });
				r.forward = false;
			}
			else if (_pending != 0)
			{
				const auto pending = _pending;
				_pending = 0;
				if (focused)
					r.before.push_back({ true, pending });
				else
					r.forward = false;
			}
			else if (_sent == scancode)
				_sent = 0;
			return r;
		}

		if (!down || (_pending == 0))
			return r;

		const auto pending = _pending;
		_pending = 0;
		if (clipboard)
		{
			_asControl = true;
			r.before.push_back({ true, _control });
		}
		else
		{
			_sent = pending;
			r.before.push_back({ true, pending });
		}
		return r;
	}

  private:
	uint32_t _control = 0;
	uint32_t _pending = 0; /* Command held back */
	uint32_t _sent = 0;    /* Command sent as the Windows key */
	bool _asControl = false;
};
